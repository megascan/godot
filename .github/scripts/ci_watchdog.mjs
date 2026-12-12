/**
 * Scheduled CI watchdog for unchecked trusted pull requests, plus target
 * resolution and commit-status publishing helpers for dispatched pr_verify.yml runs.
 *
 * Security invariants:
 * - Runs only from trusted default-branch code (never checks out untrusted PR head in watchdog).
 * - Enforces the exact same-repository, open, non-draft, default-branch trust gate as automerge.mjs.
 * - Never requires PR labels.
 * - Preserves automerge.mjs fail-closed semantics: pending/error watchdog statuses keep PRs from merging.
 */

import { isTrustedCandidate } from "./automerge.mjs";

export const PR_VERIFY_WORKFLOW_FILE = "pr_verify.yml";
export const PR_VERIFY_STATUS_CONTEXT = "PR Verify (Static Checks & Linux Unit Tests)";
export const WATCHDOG_DISPATCH_PREFIX = "CI watchdog dispatched pr_verify.yml";
export const WATCHDOG_ERROR_PREFIX = "CI watchdog dispatch failed:";
export const DEFAULT_GRACE_WINDOW_MINUTES = 5;
export const DEFAULT_COOLDOWN_MINUTES = 60;
export const DEFAULT_MAX_DISPATCHES = 5;
export const MAX_STATUS_DESCRIPTION_LENGTH = 140;

const DEFAULT_IGNORED_CHECK_NAMES = ["automerge", "Automerge Queue"];

/**
 * Truncate a GitHub commit status description to the API's 140-character limit.
 * @param {string} text
 * @returns {string}
 */
export function truncateStatusDescription(text) {
  const normalized = String(text || "").replace(/\s+/g, " ").trim();
  if (normalized.length <= MAX_STATUS_DESCRIPTION_LENGTH) {
    return normalized;
  }
  return `${normalized.slice(0, MAX_STATUS_DESCRIPTION_LENGTH - 3)}...`;
}

/**
 * Check whether a check run name or commit status context should be ignored
 * (matching automerge.mjs ignore rules).
 * @param {string} name
 * @param {Set<string>} ignoredSet
 * @returns {boolean}
 */
function isIgnoredCheckName(name, ignoredSet) {
  const lower = (name || "").toLowerCase();
  if (!lower) return true;
  return ignoredSet.has(lower) || lower.includes("automerge");
}

/**
 * Check whether a commit status is a watchdog-authored pending/error marker.
 * @param {any} status
 * @returns {boolean}
 */
export function isWatchdogMarkerStatus(status) {
  if (!status || status.context !== PR_VERIFY_STATUS_CONTEXT) return false;
  const desc = String(status.description || "");
  if (status.state === "pending" && desc.startsWith(WATCHDOG_DISPATCH_PREFIX)) {
    return true;
  }
  if (status.state === "error" && desc.startsWith(WATCHDOG_ERROR_PREFIX)) {
    return true;
  }
  return false;
}

/**
 * Inspect check runs and commit statuses for a PR head SHA to determine
 * whether it has zero real checks or an active watchdog cooldown marker.
 *
 * @param {any[]} checkRuns
 * @param {{ state?: string, statuses?: any[] }} combinedStatus
 * @param {{ ignoreCheckNames?: string[], nowMs?: number, cooldownMinutes?: number }} [options]
 * @returns {{
 *   hasRealChecks: boolean,
 *   realCheckCount: number,
 *   hasActiveCooldown: boolean,
 *   watchdogMarker: any | null,
 * }}
 */
export function inspectPrChecks(checkRuns = [], combinedStatus = {}, options = {}) {
  const {
    ignoreCheckNames = DEFAULT_IGNORED_CHECK_NAMES,
    nowMs = Date.now(),
    cooldownMinutes = DEFAULT_COOLDOWN_MINUTES,
  } = options;

  const ignoredSet = new Set(ignoreCheckNames.map((s) => s.toLowerCase()));
  let realCheckCount = 0;

  for (const run of checkRuns) {
    if (isIgnoredCheckName(run?.name, ignoredSet)) continue;
    realCheckCount += 1;
  }

  let watchdogMarker = null;
  const statuses = combinedStatus?.statuses || [];
  for (const status of statuses) {
    if (isIgnoredCheckName(status?.context, ignoredSet)) continue;
    if (isWatchdogMarkerStatus(status)) {
      watchdogMarker = status;
      continue;
    }
    realCheckCount += 1;
  }

  let hasActiveCooldown = false;
  if (watchdogMarker) {
    const markerTimeMs = Date.parse(watchdogMarker.updated_at || watchdogMarker.created_at || "");
    const cooldownMs = Math.max(0, cooldownMinutes) * 60 * 1000;
    if (Number.isFinite(markerTimeMs) && nowMs - markerTimeMs < cooldownMs) {
      hasActiveCooldown = true;
    }
  }

  return {
    hasRealChecks: realCheckCount > 0,
    realCheckCount,
    hasActiveCooldown,
    watchdogMarker,
  };
}

/**
 * Determine whether a timestamp is still within the grace window.
 * @param {number} referenceTimeMs
 * @param {number} nowMs
 * @param {number} graceWindowMinutes
 * @returns {boolean}
 */
export function isWithinGraceWindow(referenceTimeMs, nowMs, graceWindowMinutes = DEFAULT_GRACE_WINDOW_MINUTES) {
  if (!Number.isFinite(referenceTimeMs) || !Number.isFinite(nowMs)) {
    return false;
  }
  const graceMs = Math.max(0, graceWindowMinutes) * 60 * 1000;
  return nowMs - referenceTimeMs < graceMs;
}

/**
 * Compute final commit status state and description for a dispatched pr_verify.yml run.
 * @param {string} staticChecksResult
 * @param {string} unitTestsResult
 * @returns {{ state: "success" | "failure" | "error", description: string }}
 */
export function computePrVerifyOutcome(staticChecksResult, unitTestsResult) {
  const staticRes = String(staticChecksResult || "failure").toLowerCase();
  const unitRes = String(unitTestsResult || "skipped").toLowerCase();

  if (staticRes === "cancelled" || unitRes === "cancelled") {
    return {
      state: "error",
      description: "PR Verify workflow was cancelled",
    };
  }

  if (staticRes === "success" && unitRes === "success") {
    return {
      state: "success",
      description: "Static checks and Linux unit tests passed",
    };
  }

  if (staticRes === "success" && unitRes === "skipped") {
    return {
      state: "success",
      description: "Static checks passed (Linux unit tests skipped)",
    };
  }

  if (staticRes !== "success") {
    return {
      state: "failure",
      description: truncateStatusDescription(`Static checks ${staticRes} (Linux unit tests ${unitRes})`),
    };
  }

  return {
    state: "failure",
    description: truncateStatusDescription(`Linux unit tests ${unitRes} (Static checks passed)`),
  };
}

/**
 * Create a lightweight workflow-dispatch client using a scoped GitHub App token
 * and standard fetch so dispatch authentication is isolated from GITHUB_TOKEN.
 *
 * @param {string} token
 * @param {{ apiUrl?: string, fetchImpl?: typeof fetch }} [options]
 */
export function createAppDispatchClient(token, { apiUrl = "https://api.github.com", fetchImpl = fetch } = {}) {
  const baseUrl = String(apiUrl || "https://api.github.com").replace(/\/+$/, "");
  return {
    rest: {
      actions: {
        async createWorkflowDispatch({ owner, repo, workflow_id, ref, inputs }) {
          const url = `${baseUrl}/repos/${encodeURIComponent(owner)}/${encodeURIComponent(repo)}/actions/workflows/${encodeURIComponent(workflow_id)}/dispatches`;
          const response = await fetchImpl(url, {
            method: "POST",
            headers: {
              Accept: "application/vnd.github+json",
              Authorization: `Bearer ${token}`,
              "Content-Type": "application/json",
              "X-GitHub-Api-Version": "2022-11-28",
            },
            body: JSON.stringify({ ref, inputs }),
          });
          if (!response.ok) {
            let apiMessage = response.statusText || "Request failed";
            try {
              const payload = await response.json();
              if (payload?.message) {
                apiMessage = payload.message;
              }
            } catch {
              // Ignore non-JSON error bodies.
            }
            const err = new Error(apiMessage);
            err.status = response.status;
            throw err;
          }
          return { status: response.status };
        },
      },
    },
  };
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

async function resolveLatestCommitTimeMs(github, owner, repo, pr) {
  const prCreatedMs = Date.parse(pr.created_at || "");
  let commitTimeMs = NaN;

  try {
    const commitResp = await github.rest.repos.getCommit({
      owner,
      repo,
      ref: pr.head.sha,
    });
    const commitDate = commitResp?.data?.commit?.committer?.date || commitResp?.data?.commit?.author?.date;
    commitTimeMs = Date.parse(commitDate || "");
  } catch {
    commitTimeMs = Date.parse(pr.updated_at || "");
  }

  if (Number.isFinite(commitTimeMs) && Number.isFinite(prCreatedMs)) {
    return Math.max(commitTimeMs, prCreatedMs);
  }
  if (Number.isFinite(commitTimeMs)) return commitTimeMs;
  if (Number.isFinite(prCreatedMs)) return prCreatedMs;
  return Date.parse(pr.updated_at || "");
}

/**
 * Publish a commit status under PR_VERIFY_STATUS_CONTEXT.
 */
export async function publishPrVerifyStatus({
  github,
  owner,
  repo,
  headSha,
  state,
  description,
  targetUrl,
}) {
  const payload = {
    owner,
    repo,
    sha: headSha,
    state,
    context: PR_VERIFY_STATUS_CONTEXT,
    description: truncateStatusDescription(description),
  };
  if (targetUrl) {
    payload.target_url = targetUrl;
  }
  return github.rest.repos.createCommitStatus(payload);
}

/**
 * Build a clear diagnostic message when workflow_dispatch fails.
 * @param {any} err
 * @returns {string}
 */
export function formatDispatchError(err) {
  const status = err?.status ? `HTTP ${err.status}: ` : "";
  const message = err?.message || String(err || "Unknown error");
  return `${status}${message}`;
}

/**
 * Run the scheduled / manual CI watchdog to dispatch pr_verify.yml for
 * trusted open PRs with zero checks after a grace window.
 *
 * @param {{
 *   github: any,
 *   dispatchGithub?: any | null,
 *   context: any,
 *   appTokenError?: string,
 *   workflowFile?: string,
 *   graceWindowMinutes?: number,
 *   cooldownMinutes?: number,
 *   maxDispatches?: number,
 *   targetPrNumber?: number | null,
 *   dryRun?: boolean,
 *   nowMs?: number,
 *   runUrl?: string,
 *   logger?: any,
 * }} options
 */
export async function runCiWatchdog({
  github,
  dispatchGithub = null,
  context,
  appTokenError = "",
  workflowFile = PR_VERIFY_WORKFLOW_FILE,
  graceWindowMinutes = DEFAULT_GRACE_WINDOW_MINUTES,
  cooldownMinutes = DEFAULT_COOLDOWN_MINUTES,
  maxDispatches = DEFAULT_MAX_DISPATCHES,
  targetPrNumber = null,
  dryRun = false,
  nowMs = Date.now(),
  runUrl = "",
  logger = console,
}) {
  const owner = context.repo.owner;
  const repo = context.repo.repo;

  const { data: repoData } = await github.rest.repos.get({ owner, repo });
  const defaultBranch = repoData.default_branch || "master";

  const openPrs = await paginateAll(github, github.rest.pulls.list, {
    owner,
    repo,
    state: "open",
    base: defaultBranch,
  });

  let candidates = openPrs
    .filter((pr) => isTrustedCandidate(pr, owner, repo, defaultBranch))
    .sort((a, b) => a.number - b.number);

  if (targetPrNumber !== null && targetPrNumber !== undefined) {
    candidates = candidates.filter((pr) => pr.number === targetPrNumber);
  }

  const summary = {
    inspected: candidates.length,
    dispatched: 0,
    skipped: 0,
    failed: 0,
    actions: [],
  };

  const effectiveMaxDispatches = Math.max(0, Number.isFinite(maxDispatches) ? maxDispatches : DEFAULT_MAX_DISPATCHES);
  const missingTokenReason =
    appTokenError ||
    "Missing scoped GitHub App token (configure vars.AUTOMERGE_APP_ID and secrets.AUTOMERGE_APP_PRIVATE_KEY)";

  for (const pr of candidates) {
    const headSha = pr.head?.sha;
    if (!headSha) {
      summary.skipped += 1;
      summary.actions.push({ pr: pr.number, action: "skipped-missing-sha" });
      continue;
    }

    const [checkRuns, combinedStatusResp] = await Promise.all([
      listAllCheckRuns(github, owner, repo, headSha),
      github.rest.repos.getCombinedStatusForRef({ owner, repo, ref: headSha }),
    ]);

    const inspection = inspectPrChecks(checkRuns, combinedStatusResp?.data || {}, {
      nowMs,
      cooldownMinutes,
    });

    if (inspection.hasRealChecks) {
      summary.skipped += 1;
      summary.actions.push({ pr: pr.number, sha: headSha, action: "skipped-has-checks" });
      continue;
    }

    if (inspection.hasActiveCooldown) {
      logger.info(`PR #${pr.number} (${headSha.slice(0, 8)}) already has an active watchdog cooldown marker; skipping.`);
      summary.skipped += 1;
      summary.actions.push({ pr: pr.number, sha: headSha, action: "skipped-cooldown" });
      continue;
    }

    const referenceTimeMs = await resolveLatestCommitTimeMs(github, owner, repo, pr);
    if (isWithinGraceWindow(referenceTimeMs, nowMs, graceWindowMinutes)) {
      logger.info(`PR #${pr.number} (${headSha.slice(0, 8)}) is within the ${graceWindowMinutes}-minute grace window; skipping.`);
      summary.skipped += 1;
      summary.actions.push({ pr: pr.number, sha: headSha, action: "skipped-grace-window" });
      continue;
    }

    if (summary.dispatched >= effectiveMaxDispatches) {
      logger.info(`Reached per-cycle dispatch cap (${effectiveMaxDispatches}); deferring PR #${pr.number} to next cycle.`);
      summary.skipped += 1;
      summary.actions.push({ pr: pr.number, sha: headSha, action: "skipped-rate-limit" });
      continue;
    }

    if (dryRun) {
      logger.info(`[dry-run] Would dispatch ${workflowFile} for PR #${pr.number} (${headSha.slice(0, 8)}).`);
      summary.dispatched += 1;
      summary.actions.push({ pr: pr.number, sha: headSha, action: "dry-run-dispatch" });
      continue;
    }

    if (!dispatchGithub) {
      logger.error?.(`Cannot dispatch ${workflowFile} for PR #${pr.number}: ${missingTokenReason}`);
      await safePublishErrorStatus({
        github,
        owner,
        repo,
        headSha,
        errorMessage: missingTokenReason,
        targetUrl: runUrl,
        logger,
      });
      summary.failed += 1;
      summary.actions.push({
        pr: pr.number,
        sha: headSha,
        action: "dispatch-failed",
        error: missingTokenReason,
      });
      continue;
    }

    try {
      await dispatchGithub.rest.actions.createWorkflowDispatch({
        owner,
        repo,
        workflow_id: workflowFile,
        ref: defaultBranch,
        inputs: {
          pr_number: String(pr.number),
          head_sha: headSha,
        },
      });

      await publishPrVerifyStatus({
        github,
        owner,
        repo,
        headSha,
        state: "pending",
        description: `${WATCHDOG_DISPATCH_PREFIX} for PR #${pr.number}`,
        targetUrl: runUrl,
      });

      logger.info(`Dispatched ${workflowFile} for PR #${pr.number} (${headSha.slice(0, 8)}).`);
      summary.dispatched += 1;
      summary.actions.push({ pr: pr.number, sha: headSha, action: "dispatched" });
    } catch (err) {
      const errorMessage = formatDispatchError(err);
      logger.error?.(`Failed to dispatch ${workflowFile} for PR #${pr.number} (${headSha.slice(0, 8)}): ${errorMessage}`);
      await safePublishErrorStatus({
        github,
        owner,
        repo,
        headSha,
        errorMessage,
        targetUrl: runUrl,
        logger,
      });
      summary.failed += 1;
      summary.actions.push({
        pr: pr.number,
        sha: headSha,
        action: "dispatch-failed",
        error: errorMessage,
      });
    }
  }

  return summary;
}

async function safePublishErrorStatus({ github, owner, repo, headSha, errorMessage, targetUrl, logger }) {
  try {
    await publishPrVerifyStatus({
      github,
      owner,
      repo,
      headSha,
      state: "error",
      description: `${WATCHDOG_ERROR_PREFIX} ${errorMessage}`,
      targetUrl,
    });
  } catch (statusErr) {
    logger.warn?.(`Failed to publish error commit status for ${headSha.slice(0, 8)}: ${statusErr?.message || statusErr}`);
  }
}

/**
 * Resolve and validate the trusted PR target for a workflow_dispatch run of pr_verify.yml.
 * Rejects forks, drafts, closed PRs, non-default base branches, and mismatched head SHAs.
 *
 * @param {{
 *   github: any,
 *   owner: string,
 *   repo: string,
 *   prNumber?: string | number | null,
 *   headSha?: string | null,
 * }} options
 * @returns {Promise<{ prNumber: number, headSha: string, baseSha: string, headRef: string } | null>}
 */
export async function resolvePrVerifyTarget({ github, owner, repo, prNumber = "", headSha = "" }) {
  const prNumberStr = String(prNumber ?? "").trim();
  const headShaStr = String(headSha ?? "").trim();

  if (!prNumberStr && !headShaStr) {
    return null;
  }

  const { data: repoData } = await github.rest.repos.get({ owner, repo });
  const defaultBranch = repoData.default_branch || "master";

  let pr = null;
  if (prNumberStr) {
    const parsedNumber = Number.parseInt(prNumberStr, 10);
    if (!Number.isInteger(parsedNumber) || parsedNumber <= 0 || String(parsedNumber) !== prNumberStr) {
      throw new Error(`Invalid pr_number input: "${prNumberStr}"`);
    }
    const { data } = await github.rest.pulls.get({
      owner,
      repo,
      pull_number: parsedNumber,
    });
    pr = data;
  } else {
    const openPrs = await paginateAll(github, github.rest.pulls.list, {
      owner,
      repo,
      state: "open",
      base: defaultBranch,
    });
    pr = openPrs.find((candidate) => candidate?.head?.sha === headShaStr) || null;
    if (!pr) {
      throw new Error(`No open pull request targeting ${defaultBranch} found with head SHA ${headShaStr}`);
    }
  }

  if (!isTrustedCandidate(pr, owner, repo, defaultBranch)) {
    throw new Error(
      `Refusing to verify PR #${pr?.number ?? prNumberStr}: PR must be open, non-draft, targeting ${defaultBranch}, and from ${owner}/${repo}`,
    );
  }

  if (headShaStr && pr.head?.sha !== headShaStr) {
    throw new Error(
      `PR #${pr.number} head SHA mismatch: expected ${headShaStr}, found ${pr.head?.sha}`,
    );
  }

  return {
    prNumber: pr.number,
    headSha: pr.head.sha,
    baseSha: pr.base.sha,
    headRef: pr.head.ref,
  };
}
