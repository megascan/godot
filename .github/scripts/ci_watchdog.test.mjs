import test from "node:test";
import assert from "node:assert/strict";

import { evaluateChecks } from "./automerge.mjs";
import {
  PR_VERIFY_STATUS_CONTEXT,
  WATCHDOG_DISPATCH_PREFIX,
  WATCHDOG_ERROR_PREFIX,
  computePrVerifyOutcome,
  createAppDispatchClient,
  inspectPrChecks,
  isWithinGraceWindow,
  publishPrVerifyStatus,
  resolvePrVerifyTarget,
  runCiWatchdog,
  truncateStatusDescription,
} from "./ci_watchdog.mjs";

const OWNER = "megascan";
const REPO = "godot";
const DEFAULT_BRANCH = "master";
const NOW_MS = Date.parse("2026-12-12T10:00:00Z");

function makePr(number, overrides = {}) {
  return {
    number,
    state: "open",
    draft: false,
    title: `Fix #${number}`,
    labels: [],
    created_at: "2026-12-12T08:00:00Z",
    updated_at: "2026-12-12T08:00:00Z",
    base: { ref: DEFAULT_BRANCH, sha: "base000000000000000000000000000000000000" },
    head: {
      ref: `stitch/fix-${number}`,
      sha: `sha${String(number).padStart(37, "0")}`,
      repo: { full_name: `${OWNER}/${REPO}` },
    },
    ...overrides,
  };
}

function createMockGithub({
  openPrs = [],
  checkRunsBySha = {},
  statusesBySha = {},
  commitDatesBySha = {},
  dispatchError = null,
} = {}) {
  const dispatched = [];
  const publishedStatuses = [];

  const github = {
    rest: {
      repos: {
        async get() {
          return { data: { default_branch: DEFAULT_BRANCH } };
        },
        async getCombinedStatusForRef({ ref }) {
          return { data: { statuses: statusesBySha[ref] || [] } };
        },
        async getCommit({ ref }) {
          const date = commitDatesBySha[ref] || "2026-12-12T08:00:00Z";
          return { data: { commit: { committer: { date } } } };
        },
        async createCommitStatus(payload) {
          publishedStatuses.push(payload);
          return { data: payload };
        },
      },
      pulls: {
        async list() {
          return { data: openPrs };
        },
        async get({ pull_number }) {
          const pr = openPrs.find((p) => p.number === pull_number);
          if (!pr) {
            const err = new Error("Not Found");
            err.status = 404;
            throw err;
          }
          return { data: pr };
        },
      },
      checks: {
        async listForRef({ ref }) {
          return { data: { check_runs: checkRunsBySha[ref] || [] } };
        },
      },
    },
  };

  const dispatchGithub = {
    rest: {
      actions: {
        async createWorkflowDispatch(payload) {
          if (dispatchError) {
            throw dispatchError;
          }
          dispatched.push(payload);
          return { status: 204 };
        },
      },
    },
  };

  const context = {
    repo: { owner: OWNER, repo: REPO },
  };

  const silentLogger = {
    info() {},
    warn() {},
    error() {},
  };

  return { github, dispatchGithub, context, dispatched, publishedStatuses, silentLogger };
}

test("inspectPrChecks ignores automerge checks and detects zero real checks", () => {
  const result = inspectPrChecks(
    [{ id: 1, name: "Automerge Queue", status: "completed", conclusion: "success" }],
    { statuses: [{ context: "automerge", state: "success" }] },
    { nowMs: NOW_MS },
  );
  assert.equal(result.hasRealChecks, false);
  assert.equal(result.realCheckCount, 0);
  assert.equal(result.hasActiveCooldown, false);
});

test("inspectPrChecks recognizes active cooldown marker and expires after cooldown window", () => {
  const recentMarker = {
    context: PR_VERIFY_STATUS_CONTEXT,
    state: "pending",
    description: `${WATCHDOG_DISPATCH_PREFIX} for PR #19`,
    updated_at: "2026-12-12T09:40:00Z", // 20 min ago
  };
  const withinCooldown = inspectPrChecks([], { statuses: [recentMarker] }, { nowMs: NOW_MS, cooldownMinutes: 60 });
  assert.equal(withinCooldown.hasRealChecks, false);
  assert.equal(withinCooldown.hasActiveCooldown, true);

  const expiredMarker = {
    ...recentMarker,
    updated_at: "2026-12-12T08:30:00Z", // 90 min ago
  };
  const pastCooldown = inspectPrChecks([], { statuses: [expiredMarker] }, { nowMs: NOW_MS, cooldownMinutes: 60 });
  assert.equal(pastCooldown.hasRealChecks, false);
  assert.equal(pastCooldown.hasActiveCooldown, false);
});

test("inspectPrChecks treats completed PR Verify status as real check", () => {
  const completedStatus = {
    context: PR_VERIFY_STATUS_CONTEXT,
    state: "success",
    description: "Static checks and Linux unit tests passed",
    updated_at: "2026-12-12T09:00:00Z",
  };
  const result = inspectPrChecks([], { statuses: [completedStatus] }, { nowMs: NOW_MS });
  assert.equal(result.hasRealChecks, true);
  assert.equal(result.realCheckCount, 1);
});

test("isWithinGraceWindow enforces 5-minute grace period", () => {
  const fourMinutesAgo = NOW_MS - 4 * 60 * 1000;
  const sixMinutesAgo = NOW_MS - 6 * 60 * 1000;
  assert.equal(isWithinGraceWindow(fourMinutesAgo, NOW_MS, 5), true);
  assert.equal(isWithinGraceWindow(sixMinutesAgo, NOW_MS, 5), false);
});

test("runCiWatchdog skips forks, drafts, non-master PRs, and PRs within grace window, and dispatches unlabeled trusted PRs", async () => {
  const trustedOld = makePr(19);
  const trustedRecentCommit = makePr(20);
  const forkPr = makePr(21, {
    head: { ref: "patch", sha: "forksha000000000000000000000000000000000", repo: { full_name: "external/godot" } },
  });
  const draftPr = makePr(22, { draft: true });
  const nonMasterPr = makePr(23, { base: { ref: "4.3", sha: "base43" } });
  const alreadyCheckedPr = makePr(24);

  const { github, dispatchGithub, context, dispatched, publishedStatuses, silentLogger } = createMockGithub({
    openPrs: [trustedOld, trustedRecentCommit, forkPr, draftPr, nonMasterPr, alreadyCheckedPr],
    checkRunsBySha: {
      [alreadyCheckedPr.head.sha]: [{ id: 10, name: "Static checks", status: "completed", conclusion: "success" }],
    },
    commitDatesBySha: {
      [trustedOld.head.sha]: "2026-12-12T09:00:00Z",
      [trustedRecentCommit.head.sha]: "2026-12-12T09:57:00Z", // 3 min ago -> inside 5 min grace window
    },
  });

  const summary = await runCiWatchdog({
    github,
    dispatchGithub,
    context,
    nowMs: NOW_MS,
    runUrl: "https://github.com/megascan/godot/actions/runs/999",
    logger: silentLogger,
  });

  assert.equal(summary.inspected, 3); // PR #19, #20, #24 (fork, draft, non-master excluded)
  assert.equal(summary.dispatched, 1);
  assert.equal(summary.failed, 0);
  assert.equal(dispatched.length, 1);
  assert.deepEqual(dispatched[0], {
    owner: OWNER,
    repo: REPO,
    workflow_id: "pr_verify.yml",
    ref: DEFAULT_BRANCH,
    inputs: {
      pr_number: "19",
      head_sha: trustedOld.head.sha,
    },
  });

  assert.equal(publishedStatuses.length, 1);
  assert.equal(publishedStatuses[0].sha, trustedOld.head.sha);
  assert.equal(publishedStatuses[0].state, "pending");
  assert.equal(publishedStatuses[0].context, PR_VERIFY_STATUS_CONTEXT);
  assert.ok(publishedStatuses[0].description.startsWith(WATCHDOG_DISPATCH_PREFIX));

  const actionByPr = Object.fromEntries(summary.actions.map((a) => [a.pr, a.action]));
  assert.equal(actionByPr[19], "dispatched");
  assert.equal(actionByPr[20], "skipped-grace-window");
  assert.equal(actionByPr[24], "skipped-has-checks");
});

test("runCiWatchdog caps dispatches per cycle and deduplicates across cycles", async () => {
  const prs = [19, 20, 21, 22].map((n) => makePr(n));
  const { github, dispatchGithub, context, dispatched, publishedStatuses, silentLogger } = createMockGithub({
    openPrs: prs,
  });

  const summary = await runCiWatchdog({
    github,
    dispatchGithub,
    context,
    maxDispatches: 2,
    nowMs: NOW_MS,
    logger: silentLogger,
  });

  assert.equal(summary.dispatched, 2);
  assert.equal(dispatched.map((d) => d.inputs.pr_number).join(","), "19,20");
  assert.equal(summary.actions.filter((a) => a.action === "skipped-rate-limit").length, 2);

  // Simulate next cycle 10 minutes later where PR #19 and #20 have the pending watchdog marker.
  const statusesBySha = {};
  for (const st of publishedStatuses) {
    statusesBySha[st.sha] = [{ ...st, updated_at: "2026-12-12T10:00:00Z" }];
  }
  const cycle2 = createMockGithub({ openPrs: prs, statusesBySha });
  const summary2 = await runCiWatchdog({
    github: cycle2.github,
    dispatchGithub: cycle2.dispatchGithub,
    context: cycle2.context,
    maxDispatches: 2,
    nowMs: NOW_MS + 10 * 60 * 1000,
    logger: cycle2.silentLogger,
  });

  assert.equal(summary2.dispatched, 2);
  assert.equal(cycle2.dispatched.map((d) => d.inputs.pr_number).join(","), "21,22");
  assert.equal(summary2.actions.filter((a) => a.action === "skipped-cooldown").length, 2);
});

test("runCiWatchdog reports explicit error status when App credentials are missing or dispatch fails", async () => {
  const pr = makePr(19);

  // Case 1: Missing App token
  const missingTokenMock = createMockGithub({ openPrs: [pr] });
  const missingSummary = await runCiWatchdog({
    github: missingTokenMock.github,
    dispatchGithub: null,
    context: missingTokenMock.context,
    appTokenError: "vars.AUTOMERGE_APP_ID is not configured",
    nowMs: NOW_MS,
    runUrl: "https://github.com/megascan/godot/actions/runs/1001",
    logger: missingTokenMock.silentLogger,
  });

  assert.equal(missingSummary.failed, 1);
  assert.equal(missingSummary.actions[0].action, "dispatch-failed");
  assert.match(missingSummary.actions[0].error, /AUTOMERGE_APP_ID/);
  assert.equal(missingTokenMock.publishedStatuses[0].state, "error");
  assert.ok(missingTokenMock.publishedStatuses[0].description.startsWith(WATCHDOG_ERROR_PREFIX));

  // Case 2: Repository Actions policy blocks dispatch (HTTP 403)
  const policyErr = new Error("Actions is disabled on this repository");
  policyErr.status = 403;
  const policyMock = createMockGithub({ openPrs: [pr], dispatchError: policyErr });
  const policySummary = await runCiWatchdog({
    github: policyMock.github,
    dispatchGithub: policyMock.dispatchGithub,
    context: policyMock.context,
    nowMs: NOW_MS,
    logger: policyMock.silentLogger,
  });

  assert.equal(policySummary.failed, 1);
  assert.match(policySummary.actions[0].error, /HTTP 403: Actions is disabled/);
  assert.equal(policyMock.publishedStatuses[0].state, "error");
  assert.match(policyMock.publishedStatuses[0].description, /HTTP 403/);
});

test("automerge evaluateChecks remains fail-closed while pending and passes when pr_verify publishes success", () => {
  // 1. Zero checks -> pending (fail-closed)
  assert.equal(evaluateChecks([], { statuses: [] }).state, "pending");

  // 2. Watchdog dispatched marker -> pending (fail-closed)
  const pendingCheck = evaluateChecks([], {
    statuses: [
      {
        context: PR_VERIFY_STATUS_CONTEXT,
        state: "pending",
        description: `${WATCHDOG_DISPATCH_PREFIX} for PR #19`,
      },
    ],
  });
  assert.equal(pendingCheck.state, "pending");

  // 3. pr_verify.yml completed and published success -> passed!
  const outcome = computePrVerifyOutcome("success", "success");
  assert.equal(outcome.state, "success");
  const passedCheck = evaluateChecks([], {
    statuses: [
      {
        context: PR_VERIFY_STATUS_CONTEXT,
        state: outcome.state,
        description: outcome.description,
      },
    ],
  });
  assert.equal(passedCheck.state, "passed");

  // 4. Watchdog dispatch error -> failed (fail-closed)
  const failedCheck = evaluateChecks([], {
    statuses: [
      {
        context: PR_VERIFY_STATUS_CONTEXT,
        state: "error",
        description: `${WATCHDOG_ERROR_PREFIX} HTTP 403`,
      },
    ],
  });
  assert.equal(failedCheck.state, "failed");
});

test("resolvePrVerifyTarget validates trusted PRs by pr_number or head_sha and rejects forks/drafts/mismatches", async () => {
  const trusted = makePr(19);
  const fork = makePr(21, {
    head: { ref: "patch", sha: "forksha", repo: { full_name: "attacker/godot" } },
  });
  const draft = makePr(22, { draft: true });

  const { github } = createMockGithub({ openPrs: [trusted, fork, draft] });

  // Empty inputs -> null (standard non-PR dispatch)
  assert.equal(await resolvePrVerifyTarget({ github, owner: OWNER, repo: REPO }), null);

  // By pr_number
  const byNumber = await resolvePrVerifyTarget({ github, owner: OWNER, repo: REPO, prNumber: "19" });
  assert.equal(byNumber.prNumber, 19);
  assert.equal(byNumber.headSha, trusted.head.sha);
  assert.equal(byNumber.baseSha, trusted.base.sha);

  // By head_sha only
  const bySha = await resolvePrVerifyTarget({ github, owner: OWNER, repo: REPO, headSha: trusted.head.sha });
  assert.equal(bySha.prNumber, 19);

  // Rejects fork PR
  await assert.rejects(
    () => resolvePrVerifyTarget({ github, owner: OWNER, repo: REPO, prNumber: "21" }),
    /Refusing to verify PR #21/,
  );

  // Rejects draft PR
  await assert.rejects(
    () => resolvePrVerifyTarget({ github, owner: OWNER, repo: REPO, prNumber: "22" }),
    /Refusing to verify PR #22/,
  );

  // Rejects SHA mismatch
  await assert.rejects(
    () => resolvePrVerifyTarget({ github, owner: OWNER, repo: REPO, prNumber: "19", headSha: "deadbeef" }),
    /head SHA mismatch/,
  );
});

test("createAppDispatchClient sends authenticated workflow_dispatch POST and surfaces API errors", async () => {
  const calls = [];
  const client = createAppDispatchClient("ghs_test_token", {
    apiUrl: "https://api.github.com",
    fetchImpl: async (url, init) => {
      calls.push({ url, init });
      return { ok: true, status: 204 };
    },
  });

  await client.rest.actions.createWorkflowDispatch({
    owner: OWNER,
    repo: REPO,
    workflow_id: "pr_verify.yml",
    ref: "master",
    inputs: { pr_number: "19" },
  });

  assert.equal(calls.length, 1);
  assert.equal(calls[0].url, "https://api.github.com/repos/megascan/godot/actions/workflows/pr_verify.yml/dispatches");
  assert.equal(calls[0].init.headers.Authorization, "Bearer ghs_test_token");

  const failingClient = createAppDispatchClient("ghs_test_token", {
    fetchImpl: async () => ({
      ok: false,
      status: 403,
      statusText: "Forbidden",
      async json() {
        return { message: "Resource not accessible by integration" };
      },
    }),
  });

  await assert.rejects(
    () =>
      failingClient.rest.actions.createWorkflowDispatch({
        owner: OWNER,
        repo: REPO,
        workflow_id: "pr_verify.yml",
        ref: "master",
        inputs: {},
      }),
    (err) => err.status === 403 && /Resource not accessible by integration/.test(err.message),
  );
});

test("truncateStatusDescription enforces 140-char GitHub API limit and publishPrVerifyStatus uses it", async () => {
  const longText = "x".repeat(200);
  const truncated = truncateStatusDescription(longText);
  assert.equal(truncated.length, 140);
  assert.ok(truncated.endsWith("..."));

  const { github, publishedStatuses } = createMockGithub();
  await publishPrVerifyStatus({
    github,
    owner: OWNER,
    repo: REPO,
    headSha: "abc123",
    state: "error",
    description: longText,
    targetUrl: "https://example.com/run/1",
  });
  assert.equal(publishedStatuses[0].description.length, 140);
  assert.equal(publishedStatuses[0].target_url, "https://example.com/run/1");
});
