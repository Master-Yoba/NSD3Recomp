#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""Reruns workflow runs whose only problem is a Mac job that GitHub never started.

GitHub cancels a Mac job after about 15 minutes when it has no machine free. Such a job has
no runner and carries the notice below. .github/workflows/retry-mac-jobs.yml runs this when one
of the workflows below ends badly, and on a timer. It leaves alone runs where anything else failed, runs
that a newer push replaced, and pull requests that are closed or have moved on.

GITHUB_REPOSITORY and GITHUB_TOKEN (actions: write, checks: read) are needed. With --dry-run it
only prints what it would rerun."""
import argparse
from datetime import datetime, timedelta, timezone
import json
import os
import sys
import urllib.error
import urllib.parse
import urllib.request

WORKFLOWS = ("release.yml", "setup-smoke.yml", "tool-tests.yml")
NEVER_STARTED = "was not acquired by Runner"
MAX_ATTEMPTS = 10
MAX_AGE = timedelta(hours=24)


class GitHub:
    def __init__(self, repo, token):
        self.base = f"https://api.github.com/repos/{repo}/"
        self.token = token

    def call(self, path, method="GET"):
        request = urllib.request.Request(self.base + path, method=method, headers={
            "Accept": "application/vnd.github+json",
            "Authorization": f"Bearer {self.token}",
            "User-Agent": "retry-mac-jobs",
        })
        with urllib.request.urlopen(request, timeout=30) as response:
            body = response.read()
        return json.loads(body) if body else None

    def runs(self, workflow, since):
        query = urllib.parse.urlencode({"per_page": 100, "created": f">={since:%Y-%m-%dT%H:%M:%SZ}"})
        return self.call(f"actions/workflows/{workflow}/runs?{query}")["workflow_runs"]

    def jobs(self, run_id):
        return self.call(f"actions/runs/{run_id}/jobs?filter=latest&per_page=100")["jobs"]

    def notices(self, job_id):
        return [note["message"] or "" for note in self.call(f"check-runs/{job_id}/annotations")]

    def open_pull_heads(self, owner, branch):
        query = urllib.parse.urlencode({"state": "open", "head": f"{owner}:{branch}"})
        return [pull["head"]["sha"] for pull in self.call(f"pulls?{query}")]

    def rerun_failed(self, run_id):
        self.call(f"actions/runs/{run_id}/rerun-failed-jobs", "POST")


def newest_runs(runs):
    """The newest run for each branch or tag: rerunning an older one could cancel the newer."""
    newest = {}
    for run in runs:
        source = (run["event"], (run["head_repository"] or {}).get("full_name"), run["head_branch"])
        if source not in newest or run["id"] > newest[source]["id"]:
            newest[source] = run
    return list(newest.values())


def never_started(github, job):
    return (job["conclusion"] in ("cancelled", "failure")
            and not job["runner_name"]
            and any(label.startswith("macos") for label in job["labels"])
            and any(NEVER_STARTED in notice for notice in github.notices(job["id"])))


def should_retry(github, run):
    if run["status"] != "completed" or run["conclusion"] not in ("cancelled", "failure"):
        return False
    if run["run_attempt"] >= MAX_ATTEMPTS:
        return False
    if run["event"] == "pull_request":
        repo = run["head_repository"]
        if not repo or run["head_sha"] not in github.open_pull_heads(repo["owner"]["login"], run["head_branch"]):
            return False
    bad = [job for job in github.jobs(run["id"]) if job["conclusion"] not in ("success", "skipped")]
    return bool(bad) and all(never_started(github, job) for job in bad)


def retry(github, now, dry_run=False):
    """Returns how many reruns GitHub refused."""
    refused = 0
    for workflow in WORKFLOWS:
        for run in newest_runs(github.runs(workflow, now - MAX_AGE)):
            if not should_retry(github, run):
                continue
            what = f"{run['name']} on {run['head_branch']}, attempt {run['run_attempt'] + 1}: {run['html_url']}"
            if dry_run:
                print(f"Would rerun {what}")
                continue
            try:
                github.rerun_failed(run["id"])
                print(f"Rerunning {what}")
            except urllib.error.HTTPError as error:
                refused += 1
                print(f"::error::GitHub refused to rerun {what} (HTTP {error.code})")
    return refused


def main():
    parser = argparse.ArgumentParser(description=__doc__.splitlines()[0])
    parser.add_argument("--dry-run", action="store_true")
    args = parser.parse_args()
    github = GitHub(os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_TOKEN"])
    return 1 if retry(github, datetime.now(timezone.utc), args.dry_run) else 0


if __name__ == "__main__":
    sys.exit(main())
