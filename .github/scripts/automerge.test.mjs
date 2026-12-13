import assert from "node:assert/strict";
import { describe, it } from "node:test";
import {
  AUTOMERGE_LABEL,
  BLOCKED_LABEL,
  resolveAppTokenOrigin,
  runAutomergeQueue,
} from "./automerge.mjs";

const silentLogger = { info: () => {}, warn: () => {}, warning: () => {}, error: () => {} };

function makePr(overrides = {}) {
  const number = overrides.number ?? 1;
  return {
    number,
    title: overrides.title ?? `PR #${number}`,
    state: "open",
    draft: false,
    mergeable: true,
    mergeable_state: "clean",
    labels: (overrides.labels ?? [AUTOMERGE_LABEL]).map((name) => ({ name })),
    base: { ref: overrides.baseRef ?? "master", sha: "base-sha" },
    head: {
      sha: overrides.headSha ?? `head-sha-${number}`,
      repo: { full_name: overrides.headRepo ?? "megascan/godot" },
    },
    ...overrides,
    ...(overrides.labels ? { labels: overrides.labels.map((name) => ({ name })) } : {}),
  };
}

function createMockGitHub(config) {
  const state = {
    prs: config.prs.map((p) => ({ ...p, labels: [...p.labels] })),
    merged: [],
    updated: [],
    updateBranchCalls: 0,
    comments: [],
    addedLabels: [],
    removedLabels: [],
  };

  const defaultBranch = config.defaultBranch ?? "master";

  const github = {
    rest: {
      repos: {
        async get() {
          return { data: { default_branch: defaultBranch } };
        },
        async getCombinedStatusForRef() {
          return { data: { state: "success", statuses: [] } };
        },
        async getCollaboratorPermissionLevel({ username }) {
          return {
            data: { permission: config.permissionsByUser?.[username] ?? "admin" },
          };
        },
        async compareCommits({ base, head }) {
          if (base === defaultBranch) {
            return { data: { behind_by: config.behindBySha?.[head] ?? 0, files: [] } };
          }
          return { data: { behind_by: 0, files: [] } };
        },
      },
      pulls: {
        async list() {
          return { data: state.prs.filter((p) => p.state === "open") };
        },
        async get({ pull_number }) {
          return { data: state.prs.find((p) => p.number === pull_number) };
        },
        async listReviews({ pull_number }) {
          return {
            data: config.reviewsByPr?.[pull_number] ?? [{ user: { login: "maintainer" }, state: "APPROVED" }],
          };
        },
        async listFiles() {
          return { data: [] };
        },
        async updateBranch({ pull_number }) {
          state.updateBranchCalls += 1;
          if (config.updateBranchError) throw config.updateBranchError;
          state.updated.push(pull_number);
          return { data: {} };
        },
        async merge({ pull_number }) {
          state.merged.push(pull_number);
          const pr = state.prs.find((p) => p.number === pull_number);
          if (pr) pr.state = "closed";
          for (const other of state.prs) {
            if (other.state === "open" && config.behindBySha) {
              config.behindBySha[other.head.sha] = (config.behindBySha[other.head.sha] ?? 0) + 1;
            }
          }
          return { data: { merged: true } };
        },
      },
      checks: {
        async listForRef({ ref }) {
          return {
            data: {
              check_runs: config.checksBySha?.[ref] ?? [
                { id: 10, name: "Static checks", status: "completed", conclusion: "success" },
              ],
            },
          };
        },
      },
      issues: {
        async removeLabel({ issue_number, name }) {
          state.removedLabels.push({ issue_number, name });
          const pr = state.prs.find((p) => p.number === issue_number);
          if (pr) pr.labels = pr.labels.filter((l) => l.name !== name);
        },
        async addLabels({ issue_number, labels }) {
          state.addedLabels.push({ issue_number, labels });
          const pr = state.prs.find((p) => p.number === issue_number);
          if (pr) {
            for (const name of labels) pr.labels.push({ name });
          }
        },
        async createComment({ issue_number, body }) {
          state.comments.push({ issue_number, body });
        },
      },
    },
  };

  const context = {
    eventName: "check_suite",
    payload: {},
    repo: { owner: "megascan", repo: "godot" },
  };

  return { github, context, state };
}

describe("resolveAppTokenOrigin", () => {
  it("allows branch updates only when App ID is configured, outcome is success, and token is present", () => {
    assert.deepEqual(
      resolveAppTokenOrigin({
        appIdConfigured: true,
        appTokenOutcome: "success",
        hasAppToken: true,
      }),
      {
        canTriggerCiOnBranchUpdate: true,
        appTokenError: "",
      },
    );
  });

  it("reports missing AUTOMERGE_APP_ID when not configured", () => {
    const result = resolveAppTokenOrigin({
      appIdConfigured: false,
      appTokenOutcome: "skipped",
      hasAppToken: false,
    });
    assert.equal(result.canTriggerCiOnBranchUpdate, false);
    assert.match(result.appTokenError, /vars\.AUTOMERGE_APP_ID/);
  });

  it("reports App token mint failure when step outcome is failure", () => {
    const result = resolveAppTokenOrigin({
      appIdConfigured: true,
      appTokenOutcome: "failure",
      hasAppToken: false,
    });
    assert.equal(result.canTriggerCiOnBranchUpdate, false);
    assert.match(result.appTokenError, /Failed to mint a GitHub App installation token/);
  });

  it("fails closed when App token output is empty despite success outcome", () => {
    const result = resolveAppTokenOrigin({
      appIdConfigured: true,
      appTokenOutcome: "success",
      hasAppToken: false,
    });
    assert.equal(result.canTriggerCiOnBranchUpdate, false);
    assert.match(result.appTokenError, /Scoped GitHub App token was not generated/);
  });
});

describe("runAutomergeQueue App token branch-update gate", () => {
  it("calls pulls.updateBranch when canTriggerCiOnBranchUpdate is true", async () => {
    const pr1 = makePr({ number: 1, labels: [AUTOMERGE_LABEL, "merge-wave-1"] });
    const pr2 = makePr({ number: 2, labels: [AUTOMERGE_LABEL, "merge-wave-1"] });
    const behindBySha = { [pr1.head.sha]: 0, [pr2.head.sha]: 0 };
    const { github, context, state } = createMockGitHub({ prs: [pr1, pr2], behindBySha });

    const actions = await runAutomergeQueue({
      github,
      context,
      canTriggerCiOnBranchUpdate: true,
      logger: silentLogger,
      mergeablePollDelayMs: 0,
    });

    assert.deepEqual(state.merged, [1]);
    assert.deepEqual(state.updated, [2]);
    assert.equal(state.updateBranchCalls, 1);
    assert.deepEqual(actions, [
      { pr: 1, action: "merged" },
      { pr: 2, action: "updated-branch" },
    ]);
  });

  it("refuses pulls.updateBranch when AUTOMERGE_APP_ID is missing and blocks behind PR", async () => {
    const pr = makePr({ number: 10, labels: [AUTOMERGE_LABEL, "merge-wave-1"], mergeable_state: "behind" });
    const { github, context, state } = createMockGitHub({
      prs: [pr],
      behindBySha: { [pr.head.sha]: 3 },
    });
    const warnings = [];
    const logger = { info: () => {}, warning: (msg) => warnings.push(msg), error: () => {} };
    const origin = resolveAppTokenOrigin({
      appIdConfigured: false,
      appTokenOutcome: "skipped",
      hasAppToken: false,
    });

    const actions = await runAutomergeQueue({
      github,
      context,
      canTriggerCiOnBranchUpdate: origin.canTriggerCiOnBranchUpdate,
      appTokenError: origin.appTokenError,
      logger,
      mergeablePollDelayMs: 0,
    });

    assert.equal(state.updateBranchCalls, 0);
    assert.deepEqual(state.merged, []);
    assert.deepEqual(state.removedLabels, [{ issue_number: 10, name: AUTOMERGE_LABEL }]);
    assert.deepEqual(state.addedLabels, [{ issue_number: 10, labels: [BLOCKED_LABEL] }]);
    assert.equal(state.comments.length, 1);
    assert.match(state.comments[0].body, /vars\.AUTOMERGE_APP_ID/);
    assert.match(state.comments[0].body, /Update branch/);
    assert.equal(warnings.length, 1);
    assert.match(warnings[0], /PR #10/);
    assert.deepEqual(actions, [
      { pr: 10, action: "blocked-missing-app-token", reason: origin.appTokenError },
    ]);
  });

  it("refuses pulls.updateBranch when App token minting fails and posts mint-failure diagnostics", async () => {
    const pr = makePr({ number: 11, labels: [AUTOMERGE_LABEL] });
    const { github, context, state } = createMockGitHub({
      prs: [pr],
      behindBySha: { [pr.head.sha]: 1 },
    });
    const warnings = [];
    const logger = { info: () => {}, warning: (msg) => warnings.push(msg), error: () => {} };
    const origin = resolveAppTokenOrigin({
      appIdConfigured: true,
      appTokenOutcome: "failure",
      hasAppToken: false,
    });

    const actions = await runAutomergeQueue({
      github,
      context,
      canTriggerCiOnBranchUpdate: origin.canTriggerCiOnBranchUpdate,
      appTokenError: origin.appTokenError,
      logger,
      mergeablePollDelayMs: 0,
    });

    assert.equal(state.updateBranchCalls, 0);
    assert.deepEqual(state.removedLabels, [{ issue_number: 11, name: AUTOMERGE_LABEL }]);
    assert.deepEqual(state.addedLabels, [{ issue_number: 11, labels: [BLOCKED_LABEL] }]);
    assert.match(state.comments[0].body, /Failed to mint a GitHub App installation token/);
    assert.match(state.comments[0].body, /AUTOMERGE_APP_PRIVATE_KEY/);
    assert.equal(warnings.length, 1);
    assert.deepEqual(actions, [
      { pr: 11, action: "blocked-missing-app-token", reason: origin.appTokenError },
    ]);
  });

  it("still merges an up-to-date PR when App token is missing, then blocks a subsequent behind PR", async () => {
    const pr1 = makePr({ number: 20, labels: [AUTOMERGE_LABEL, "merge-wave-1"] });
    const pr2 = makePr({ number: 21, labels: [AUTOMERGE_LABEL, "merge-wave-1"] });
    const behindBySha = { [pr1.head.sha]: 0, [pr2.head.sha]: 0 };
    const { github, context, state } = createMockGitHub({ prs: [pr1, pr2], behindBySha });
    const origin = resolveAppTokenOrigin({
      appIdConfigured: false,
      appTokenOutcome: "skipped",
      hasAppToken: false,
    });

    const actions = await runAutomergeQueue({
      github,
      context,
      canTriggerCiOnBranchUpdate: origin.canTriggerCiOnBranchUpdate,
      appTokenError: origin.appTokenError,
      logger: silentLogger,
      mergeablePollDelayMs: 0,
    });

    assert.deepEqual(state.merged, [20]);
    assert.equal(state.updateBranchCalls, 0);
    assert.deepEqual(state.addedLabels, [{ issue_number: 21, labels: [BLOCKED_LABEL] }]);
    assert.deepEqual(actions, [
      { pr: 20, action: "merged" },
      { pr: 21, action: "blocked-missing-app-token", reason: origin.appTokenError },
    ]);
  });

  it("preserves dryRun semantics when blocking a behind PR without an App token", async () => {
    const pr = makePr({ number: 30, labels: [AUTOMERGE_LABEL] });
    const { github, context, state } = createMockGitHub({
      prs: [pr],
      behindBySha: { [pr.head.sha]: 1 },
    });
    const warnings = [];
    const logger = { info: () => {}, warning: (msg) => warnings.push(msg), error: () => {} };

    const actions = await runAutomergeQueue({
      github,
      context,
      dryRun: true,
      canTriggerCiOnBranchUpdate: false,
      appTokenError: "Repository variable `vars.AUTOMERGE_APP_ID` is not configured.",
      logger,
      mergeablePollDelayMs: 0,
    });

    assert.equal(state.updateBranchCalls, 0);
    assert.deepEqual(state.removedLabels, []);
    assert.deepEqual(state.addedLabels, []);
    assert.deepEqual(state.comments, []);
    assert.equal(warnings.length, 1);
    assert.deepEqual(actions, [
      {
        pr: 30,
        action: "blocked-missing-app-token",
        reason: "Repository variable `vars.AUTOMERGE_APP_ID` is not configured.",
      },
    ]);
  });
});
