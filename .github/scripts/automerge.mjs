/**
 * Label-driven staged wave auto-merge queue for GitHub Actions.
 *
 * Security invariants:
 * - Runs only from trusted base-branch code (never checks out PR head).
 * - Ignores draft PRs and PRs from forks.
 * - Requires at least one active maintainer approval and zero active change requests.
 * - Requires green checks on the current head SHA after updating against base.
 */

export const AUTOMERGE_LABEL = "automerge";
export const BLOCKED_LABEL = "merge-blocked";
export const WAVE_LABEL_PATTERN = /^merge-wave-(\d+)$/;
export const ALLOWED_APPROVER_PERMISSIONS = new Set(["write", "maintain", "admin"]);

const FAILING_CHECK_CONCLUSIONS = new Set([
  "failure",
  "timed_out",
  "cancelled",
  "action_required",
  "startup_failure",
  "stale",
]);

const PASSING_CHECK_CONCLUSIONS = new Set([
  "success",
  "neutral",
  "skipped",
]);

/**
 * Emit a warning compatible with both @actions/core (`warning`) and console (`warn`).
 * @param {any} logger
 * @param {string} message
 */
function emitWarning(logger, message) {
  if (typeof logger?.warning === "function") {
    logger.warning(message);
  } else if (typeof logger?.warn === "function") {
    logger.warn(message);
  } else {
    console.warn(message);
  }
}

/**
 * Derive whether branch updates can trigger downstream CI workflows based on
 * explicit GitHub App token origin metadata from the workflow step.
 * Never logs or returns raw token values.
 *
 * @param {{ appIdConfigured?: boolean | string, appTokenOutcome?: string, hasAppToken?: boolean | string }} [origin]
 * @returns {{ canTriggerCiOnBranchUpdate: boolean, appTokenError: string }}
 */
export function resolveAppTokenOrigin({
  appIdConfigured = false,
  appTokenOutcome = "",
  hasAppToken = false,
} = {}) {
  const isAppIdConfigured = appIdConfigured === true || appIdConfigured === "true";
  const hasToken = hasAppToken === true || hasAppToken === "true";
  const outcome = String(appTokenOutcome || "").trim().toLowerCase();

  if (isAppIdConfigured && hasToken && outcome === "success") {
    return {
      canTriggerCiOnBranchUpdate: true,
      appTokenError: "",
    };
  }

  if (!isAppIdConfigured) {
    return {
      canTriggerCiOnBranchUpdate: false,
      appTokenError:
        "Repository variable `vars.AUTOMERGE_APP_ID` is not configured; falling back to `GITHUB_TOKEN` cannot trigger downstream CI workflows on branch updates.",
    };
  }

  if (outcome === "failure") {
    return {
      canTriggerCiOnBranchUpdate: false,
      appTokenError:
        "Failed to mint a GitHub App installation token (`actions/create-github-app-token` failed); check `vars.AUTOMERGE_APP_ID` and `secrets.AUTOMERGE_APP_PRIVATE_KEY`.",
    };
  }

  return {
    canTriggerCiOnBranchUpdate: false,
    appTokenError: `Scoped GitHub App token was not generated (step outcome: \`${outcome || "unknown"}\`); refusing to update branch with \`GITHUB_TOKEN\`.`,
  };
}

/**
 * Extract the lowest numeric wave from a PR's labels, or null if unlabeled.
 * @param {{ name?: string }[]} labels
 * @returns {number | null}
 */
export function getWaveNumber(labels = []) {
  let lowest = null;
  for (const label of labels) {
    const name = typeof label === "string" ? label : label?.name;
    if (!name) continue;
    const match = WAVE_LABEL_PATTERN.exec(name);
    if (!match) continue;
    const wave = Number.parseInt(match[1], 10);
    if (Number.isFinite(wave) && (lowest === null || wave < lowest)) {
      lowest = wave;
    }
  }
  return lowest;
}

/**
 * Check if a PR has a specific label name.
 * @param {{ labels?: Array<{ name?: string } | string> }} pr
 * @param {string} labelName
 * @returns {boolean}
 */
export function hasLabel(pr, labelName) {
  return (pr.labels || []).some((l) => (typeof l === "string" ? l : l?.name) === labelName);
}

/**
 * Verify a PR is eligible by repository, state, draft status, and target branch.
 * Rejects forks and drafts to keep pull_request_target safe.
 * @param {any} pr
 * @param {string} owner
 * @param {string} repo
 * @param {string} defaultBranch
 * @returns {boolean}
 */
export function isTrustedCandidate(pr, owner, repo, defaultBranch) {
  if (!pr || pr.state !== "open") return false;
  if (pr.draft) return false;
  if (pr.base?.ref !== defaultBranch) return false;
  const expectedFullName = `${owner}/${repo}`.toLowerCase();
  const headFullName = pr.head?.repo?.full_name?.toLowerCase();
  if (!headFullName || headFullName !== expectedFullName) return false;
  return true;
}

/**
 * Select the ordered list of PRs eligible to be processed right now.
 *
 * Wave draining rule:
 * - If any trusted open PR carries a `merge-wave-N` label, the lowest such N is
 *   the active wave. Only PRs in that active wave with `automerge` and without
 *   `merge-blocked` are returned. Higher waves wait until Wave N has zero open PRs.
 * - If no trusted open PRs carry a `merge-wave-N` label, any trusted open PR with
 *   `automerge` and without `merge-blocked` is eligible.
 *
 * @param {any[]} openPrs
 * @param {string} owner
 * @param {string} repo
 * @param {string} defaultBranch
 * @returns {{ activeWave: number | null, activeWaveOpenCount: number, candidates: any[] }}
 */
export function selectQueueCandidates(openPrs, owner, repo, defaultBranch) {
  const trusted = openPrs.filter((pr) => isTrustedCandidate(pr, owner, repo, defaultBranch));

  let activeWave = null;
  for (const pr of trusted) {
    const wave = getWaveNumber(pr.labels);
    if (wave !== null && (activeWave === null || wave < activeWave)) {
      activeWave = wave;
    }
  }

  let pool;
  if (activeWave !== null) {
    pool = trusted.filter((pr) => getWaveNumber(pr.labels) === activeWave);
  } else {
    pool = trusted;
  }

  const candidates = pool
    .filter((pr) => hasLabel(pr, AUTOMERGE_LABEL) && !hasLabel(pr, BLOCKED_LABEL))
    .sort((a, b) => a.number - b.number);

  return {
    activeWave,
    activeWaveOpenCount: activeWave !== null ? pool.length : 0,
    candidates,
  };
}

/**
 * Check whether a repository permission level grants maintainer approval rights.
 * @param {unknown} permission
 * @returns {boolean}
 */
export function hasMaintainerPermission(permission) {
  return typeof permission === "string" && ALLOWED_APPROVER_PERMISSIONS.has(permission.toLowerCase());
}

/**
 * Summarize latest decisive review state per reviewer, requiring write, maintain,
 * or admin repository permission for counted approvers. Fails closed if no
 * permission resolver is provided or if permission lookup fails.
 *
 * @param {any[]} reviews
 * @param {{ resolvePermission?: (username: string) => Promise<string | null | undefined>, logger?: any }} [options]
 * @returns {Promise<{
 *   approved: boolean,
 *   changesRequested: boolean,
 *   approvers: string[],
 *   blockers: string[],
 *   unauthorizedApprovers: string[],
 *   permissionErrors: string[],
 * }>}
 */
export async function evaluateReviews(reviews = [], options = {}) {
  const { resolvePermission, logger = console } = options;
  const latestByUser = new Map();
  for (const review of reviews) {
    const login = review?.user?.login;
    const state = review?.state;
    if (!login || !state) continue;
    if (state === "APPROVED" || state === "CHANGES_REQUESTED" || state === "DISMISSED") {
      latestByUser.set(login, state);
    }
  }

  const candidateApprovers = [];
  const blockers = [];
  for (const [login, state] of latestByUser.entries()) {
    if (state === "APPROVED") candidateApprovers.push(login);
    if (state === "CHANGES_REQUESTED") blockers.push(login);
  }

  const approvers = [];
  const unauthorizedApprovers = [];
  const permissionErrors = [];

  for (const login of candidateApprovers) {
    if (typeof resolvePermission !== "function") {
      permissionErrors.push(login);
      continue;
    }
    try {
      const permission = await resolvePermission(login);
      if (hasMaintainerPermission(permission)) {
        approvers.push(login);
      } else {
        unauthorizedApprovers.push(login);
      }
    } catch (err) {
      emitWarning(logger, `Failed to resolve repository permission for @${login}: ${err?.message || err}`);
      permissionErrors.push(login);
    }
  }

  return {
    approved: approvers.length > 0 && blockers.length === 0,
    changesRequested: blockers.length > 0,
    approvers,
    blockers,
    unauthorizedApprovers,
    permissionErrors,
  };
}

/**
 * Evaluate check runs and commit statuses for a commit SHA, ignoring the
 * automerge workflow's own check run(s).
 *
 * @param {any[]} checkRuns
 * @param {{ state?: string, statuses?: any[] }} combinedStatus
 * @param {{ ignoreCheckNames?: string[] }} [options]
 * @returns {{ state: 'passed' | 'pending' | 'failed', failedChecks: string[], pendingChecks: string[] }}
 */
export function evaluateChecks(checkRuns = [], combinedStatus = {}, options = {}) {
  const ignored = new Set((options.ignoreCheckNames || ["automerge", "Automerge Queue"]).map((s) => s.toLowerCase()));

  // Deduplicate check runs by name, keeping the newest (highest id) per check name.
  const latestRunsByName = new Map();
  for (const run of checkRuns) {
    const name = run?.name || "";
    if (!name) continue;
    if (ignored.has(name.toLowerCase()) || name.toLowerCase().includes("automerge")) continue;
    const prev = latestRunsByName.get(name);
    if (!prev || (run.id || 0) >= (prev.id || 0)) {
      latestRunsByName.set(name, run);
    }
  }

  const failedChecks = [];
  const pendingChecks = [];
  let totalObserved = 0;

  for (const run of latestRunsByName.values()) {
    totalObserved += 1;
    if (run.status !== "completed") {
      pendingChecks.push(run.name);
      continue;
    }
    if (FAILING_CHECK_CONCLUSIONS.has(run.conclusion)) {
      failedChecks.push(`${run.name} (${run.conclusion})`);
    } else if (!PASSING_CHECK_CONCLUSIONS.has(run.conclusion)) {
      pendingChecks.push(`${run.name} (${run.conclusion || "unknown"})`);
    }
  }

  const statuses = combinedStatus?.statuses || [];
  for (const status of statuses) {
    const ctx = status?.context || "";
    if (!ctx || ignored.has(ctx.toLowerCase()) || ctx.toLowerCase().includes("automerge")) continue;
    totalObserved += 1;
    if (status.state === "failure" || status.state === "error") {
      failedChecks.push(`${ctx} (${status.state})`);
    } else if (status.state === "pending") {
      pendingChecks.push(ctx);
    }
  }

  if (failedChecks.length > 0) {
    return { state: "failed", failedChecks, pendingChecks };
  }
  if (totalObserved === 0 || pendingChecks.length > 0) {
    return { state: "pending", failedChecks, pendingChecks };
  }
  return { state: "passed", failedChecks, pendingChecks };
}

async function paginateAll(github, method, params) {
  if (typeof github.paginate === "function") {
    return github.paginate(method, { per_page: 100, ...params });
  }
  const response = await method({ per_page: 100, ...params });
  return response?.data ?? response ?? [];
}

async function listAllCheckRuns(github, owner, repo, ref) {
  if (typeof github.paginate === "function") {
    return github.paginate(
      github.rest.checks.listForRef,
      { owner, repo, ref, per_page: 100 },
      (response) => response.data.check_runs || [],
    );
  }
  const response = await github.rest.checks.listForRef({ owner, repo, ref, per_page: 100 });
  return response?.data?.check_runs || [];
}

/**
 * Identify files modified on both the PR branch and the base branch since merge-base.
 * Uses only GitHub REST APIs (no untrusted git checkout).
 */
export async function findConflictingFiles(github, owner, repo, pr) {
  try {
    const pullRequestFiles = await paginateAll(github, github.rest.pulls.listFiles, {
      owner,
      repo,
      pull_number: pr.number,
    });
    const prPaths = new Set(pullRequestFiles.map((f) => f.filename).filter(Boolean));
    if (prPaths.size === 0) return [];

    const comparison = await github.rest.repos.compareCommits({
      owner,
      repo,
      base: pr.head.sha,
      head: pr.base.ref,
    });
    const baseFiles = comparison?.data?.files || [];
    const overlapping = [];
    for (const file of baseFiles) {
      if (file?.filename && prPaths.has(file.filename)) {
        overlapping.push(file.filename);
      }
    }
    return overlapping.sort();
  } catch {
    return [];
  }
}

/**
 * Poll pulls.get briefly when GitHub has not yet computed `mergeable`.
 */
async function getPullWithMergeable(github, owner, repo, pullNumber, { maxAttempts = 4, delayMs = 2000 } = {}) {
  let pr = null;
  for (let attempt = 0; attempt < maxAttempts; attempt += 1) {
    const { data } = await github.rest.pulls.get({ owner, repo, pull_number: pullNumber });
    pr = data;
    if (pr.mergeable !== null && pr.mergeable !== undefined) {
      return pr;
    }
    if (attempt < maxAttempts - 1 && delayMs > 0) {
      await new Promise((resolve) => setTimeout(resolve, delayMs));
    }
  }
  return pr;
}

/**
 * Remove `automerge`, add `merge-blocked`, and post an explanatory comment.
 */
async function blockPullRequest(github, owner, repo, pullNumber, reason, details = [], { dryRun = false, logger = console } = {}) {
  const lines = [
    "### Auto-merge paused (`merge-blocked`)",
    "",
    reason,
  ];
  if (details.length > 0) {
    lines.push("", ...details.map((item) => `- \`${item}\``));
  }
  lines.push(
    "",
    "Removed the `automerge` label and added `merge-blocked`. Once resolved, push the updated branch (or remove `merge-blocked` and re-apply `automerge`) to resume the queue.",
  );
  const body = lines.join("\n");

  if (dryRun) {
    logger.info(`[dry-run] Would block PR #${pullNumber}: ${reason}`);
    return;
  }

  try {
    await github.rest.issues.removeLabel({
      owner,
      repo,
      issue_number: pullNumber,
      name: AUTOMERGE_LABEL,
    });
  } catch (err) {
    if (err?.status !== 404) throw err;
  }

  await github.rest.issues.addLabels({
    owner,
    repo,
    issue_number: pullNumber,
    labels: [BLOCKED_LABEL],
  });

  await github.rest.issues.createComment({
    owner,
    repo,
    issue_number: pullNumber,
    body,
  });
}

/**
 * If a maintainer pushes a resolved rebase (`synchronize`) to a previously
 * conflict-blocked wave PR and it is now cleanly mergeable, automatically
 * remove `merge-blocked` and re-apply `automerge` so the queue resumes.
 */
async function maybeResumeAfterSynchronize(github, context, owner, repo, defaultBranch, { dryRun = false, logger = console, mergeablePollDelayMs = 2000 } = {}) {
  if (context?.eventName !== "pull_request_target" || context?.payload?.action !== "synchronize") {
    return false;
  }
  const eventPr = context.payload.pull_request;
  if (!isTrustedCandidate(eventPr, owner, repo, defaultBranch)) return false;
  if (!hasLabel(eventPr, BLOCKED_LABEL)) return false;
  if (getWaveNumber(eventPr.labels) === null) return false;

  const fullPr = await getPullWithMergeable(github, owner, repo, eventPr.number, { delayMs: mergeablePollDelayMs });
  if (fullPr.mergeable !== true || fullPr.mergeable_state === "dirty") {
    logger.info(`PR #${eventPr.number} still has conflicts after synchronize; keeping ${BLOCKED_LABEL}.`);
    return false;
  }

  logger.info(`PR #${eventPr.number} is cleanly mergeable after synchronize; resuming automerge.`);
  if (dryRun) return true;

  try {
    await github.rest.issues.removeLabel({
      owner,
      repo,
      issue_number: eventPr.number,
      name: BLOCKED_LABEL,
    });
  } catch (err) {
    if (err?.status !== 404) throw err;
  }

  await github.rest.issues.addLabels({
    owner,
    repo,
    issue_number: eventPr.number,
    labels: [AUTOMERGE_LABEL],
  });

  await github.rest.issues.createComment({
    owner,
    repo,
    issue_number: eventPr.number,
    body: "Detected a cleanly mergeable rebase on this wave PR. Removed `merge-blocked` and re-applied `automerge`; waiting for fresh CI checks to pass.",
  });
  return true;
}

/**
 * Process the staged wave auto-merge queue for a repository.
 *
 * @param {{
 *   github: any,
 *   context: any,
 *   dryRun?: boolean,
 *   canTriggerCiOnBranchUpdate?: boolean,
 *   appTokenError?: string,
 *   logger?: any,
 *   mergeablePollDelayMs?: number,
 *   maxIterations?: number,
 * }} options
 */
export async function runAutomergeQueue({
  github,
  context,
  dryRun = false,
  canTriggerCiOnBranchUpdate = false,
  appTokenError = "",
  logger = console,
  mergeablePollDelayMs = 2000,
  maxIterations = 20,
}) {
  const owner = context.repo.owner;
  const repo = context.repo.repo;

  const { data: repoData } = await github.rest.repos.get({ owner, repo });
  const defaultBranch = repoData.default_branch || "main";

  await maybeResumeAfterSynchronize(github, context, owner, repo, defaultBranch, {
    dryRun,
    logger,
    mergeablePollDelayMs,
  });

  const permissionCache = new Map();
  const resolvePermission = async (username) => {
    if (permissionCache.has(username)) {
      return permissionCache.get(username);
    }
    const response = await github.rest.repos.getCollaboratorPermissionLevel({
      owner,
      repo,
      username,
    });
    const permission = response?.data?.permission;
    if (typeof permission !== "string" || permission.length === 0) {
      throw new Error(`Missing repository permission for ${username}`);
    }
    permissionCache.set(username, permission);
    return permission;
  };

  const actionsTaken = [];

  for (let iteration = 0; iteration < maxIterations; iteration += 1) {
    const openPrs = await paginateAll(github, github.rest.pulls.list, {
      owner,
      repo,
      state: "open",
      base: defaultBranch,
    });

    const { activeWave, activeWaveOpenCount, candidates } = selectQueueCandidates(
      openPrs,
      owner,
      repo,
      defaultBranch,
    );

    if (candidates.length === 0) {
      if (activeWave !== null && activeWaveOpenCount > 0) {
        logger.info(
          `Wave ${activeWave} still has ${activeWaveOpenCount} open PR(s) without active automerge; waiting before advancing to later waves.`,
        );
      } else {
        logger.info("No eligible pull requests in automerge queue.");
      }
      break;
    }

    const candidate = candidates[0];
    logger.info(
      `Evaluating PR #${candidate.number} (${candidate.title})${activeWave !== null ? ` [merge-wave-${activeWave}]` : ""}`,
    );

    const pr = await getPullWithMergeable(github, owner, repo, candidate.number, {
      delayMs: mergeablePollDelayMs,
    });

    // 1. Check for merge conflicts
    if (pr.mergeable === false || pr.mergeable_state === "dirty") {
      const conflictingFiles = await findConflictingFiles(github, owner, repo, pr);
      const reason =
        conflictingFiles.length > 0
          ? `PR #${pr.number} has merge conflicts with \`${defaultBranch}\` in the following file(s):`
          : `PR #${pr.number} has merge conflicts with \`${defaultBranch}\` and cannot be updated or merged automatically.`;
      await blockPullRequest(github, owner, repo, pr.number, reason, conflictingFiles, { dryRun, logger });
      actionsTaken.push({ pr: pr.number, action: "blocked-conflict", conflictingFiles });
      if (dryRun) break;
      continue;
    }

    // 2. Check maintainer approval
    const reviews = await paginateAll(github, github.rest.pulls.listReviews, {
      owner,
      repo,
      pull_number: pr.number,
    });
    const reviewSummary = await evaluateReviews(reviews, { resolvePermission, logger });
    if (!reviewSummary.approved) {
      let reason;
      if (reviewSummary.changesRequested) {
        reason = `PR #${pr.number} has active change requests from: ${reviewSummary.blockers.map((u) => `@${u}`).join(", ")}.`;
      } else if (reviewSummary.permissionErrors.length > 0) {
        reason = `Unable to verify repository permissions for approver(s) (${reviewSummary.permissionErrors.map((u) => `@${u}`).join(", ")}); failing closed. PR #${pr.number} requires verified write, maintain, or admin approval before auto-merge.`;
      } else {
        reason = `PR #${pr.number} requires at least one approval from a maintainer with write, maintain, or admin repository permission before auto-merge.`;
      }
      await blockPullRequest(github, owner, repo, pr.number, reason, [], { dryRun, logger });
      actionsTaken.push({ pr: pr.number, action: "blocked-approval" });
      if (dryRun) break;
      continue;
    }

    // 3. Evaluate check runs and commit statuses on current head SHA
    const [checkRuns, combinedStatusResp] = await Promise.all([
      listAllCheckRuns(github, owner, repo, pr.head.sha),
      github.rest.repos.getCombinedStatusForRef({ owner, repo, ref: pr.head.sha }),
    ]);
    const checkSummary = evaluateChecks(checkRuns, combinedStatusResp?.data || {});

    if (checkSummary.state === "failed") {
      await blockPullRequest(
        github,
        owner,
        repo,
        pr.number,
        `PR #${pr.number} has failing required check(s) on commit \`${pr.head.sha.slice(0, 8)}\`:`,
        checkSummary.failedChecks,
        { dryRun, logger },
      );
      actionsTaken.push({ pr: pr.number, action: "blocked-checks", failedChecks: checkSummary.failedChecks });
      if (dryRun) break;
      continue;
    }

    // 4. Ensure PR branch is up-to-date with base before merging
    const comparison = await github.rest.repos.compareCommits({
      owner,
      repo,
      base: defaultBranch,
      head: pr.head.sha,
    });
    const behindBy = comparison?.data?.behind_by ?? 0;

    if (behindBy > 0 || pr.mergeable_state === "behind") {
      if (!canTriggerCiOnBranchUpdate) {
        const diagnostic =
          appTokenError ||
          "Missing verified GitHub App token (configure `vars.AUTOMERGE_APP_ID` and `secrets.AUTOMERGE_APP_PRIVATE_KEY`).";
        const behindSummary =
          behindBy > 0
            ? `PR #${pr.number} is behind \`${defaultBranch}\` by ${behindBy} commit(s)`
            : `PR #${pr.number} is behind \`${defaultBranch}\``;
        const reason = [
          `${behindSummary}, but auto-merge refused to update the branch because it is not running with a verified GitHub App token. Updating a PR branch with \`GITHUB_TOKEN\` suppresses downstream \`pull_request\` CI workflows and would stall the PR in \`waiting-checks\`.`,
          "",
          `- **Token status**: ${diagnostic}`,
          `- **Immediate workaround**: Update the branch manually (click **Update branch** or rebase/merge \`${defaultBranch}\` and push) so CI runs on the new commit.`,
          "- **Permanent fix**: Configure repository variable `AUTOMERGE_APP_ID` and secret `AUTOMERGE_APP_PRIVATE_KEY` for a GitHub App with `contents: write` and `pull-requests: write` permissions.",
        ].join("\n");
        emitWarning(
          logger,
          `Refusing to call pulls.updateBranch for PR #${pr.number} without a verified GitHub App token: ${diagnostic}`,
        );
        await blockPullRequest(github, owner, repo, pr.number, reason, [], { dryRun, logger });
        actionsTaken.push({ pr: pr.number, action: "blocked-missing-app-token", reason: diagnostic });
        if (dryRun) break;
        continue;
      }

      logger.info(`PR #${pr.number} is behind ${defaultBranch} by ${behindBy} commit(s); updating branch.`);
      if (dryRun) {
        actionsTaken.push({ pr: pr.number, action: "dry-run-update-branch" });
        break;
      }
      try {
        await github.rest.pulls.updateBranch({
          owner,
          repo,
          pull_number: pr.number,
          expected_head_sha: pr.head.sha,
        });
        actionsTaken.push({ pr: pr.number, action: "updated-branch" });
        logger.info(`Updated PR #${pr.number}; waiting for fresh checks on the updated commit.`);
        break;
      } catch (err) {
        const conflictingFiles = await findConflictingFiles(github, owner, repo, pr);
        const message = err?.message || "Branch update failed";
        const reason =
          conflictingFiles.length > 0
            ? `Failed to update PR #${pr.number} against \`${defaultBranch}\` (${message}). Conflicting file(s):`
            : `Failed to update PR #${pr.number} against \`${defaultBranch}\`: ${message}`;
        await blockPullRequest(github, owner, repo, pr.number, reason, conflictingFiles, { dryRun, logger });
        actionsTaken.push({ pr: pr.number, action: "blocked-update-failed", conflictingFiles });
        continue;
      }
    }

    // 5. Wait if checks are still pending (do not block, do not merge)
    if (checkSummary.state === "pending") {
      logger.info(
        `PR #${pr.number} is waiting on checks (${checkSummary.pendingChecks.join(", ") || "awaiting CI start"}).`,
      );
      actionsTaken.push({ pr: pr.number, action: "waiting-checks" });
      break;
    }

    // 6. All checks green, approved, up-to-date, and mergeable -> squash-merge!
    logger.info(`Squash-merging PR #${pr.number} (${pr.head.sha.slice(0, 8)}) into ${defaultBranch}.`);
    if (dryRun) {
      actionsTaken.push({ pr: pr.number, action: "dry-run-merge" });
      break;
    }

    try {
      await github.rest.pulls.merge({
        owner,
        repo,
        pull_number: pr.number,
        sha: pr.head.sha,
        merge_method: "squash",
      });
      actionsTaken.push({ pr: pr.number, action: "merged" });
      logger.info(`Successfully squash-merged PR #${pr.number}. Advancing queue.`);
      // Continue loop so the next PR in the wave/queue immediately updates against the new base.
    } catch (err) {
      const conflictingFiles = await findConflictingFiles(github, owner, repo, pr);
      const message = err?.message || "Merge failed";
      await blockPullRequest(
        github,
        owner,
        repo,
        pr.number,
        `Failed to squash-merge PR #${pr.number}: ${message}`,
        conflictingFiles,
        { dryRun, logger },
      );
      actionsTaken.push({ pr: pr.number, action: "blocked-merge-failed", conflictingFiles });
    }
  }

  return actionsTaken;
}
