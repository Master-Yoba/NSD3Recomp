# SPDX-License-Identifier: GPL-3.0-or-later
"""Which workflow runs tools/github/retry_mac_jobs.py reruns, on made-up runs: no network."""
import contextlib
from datetime import datetime, timezone
import io
from pathlib import Path
import sys
import unittest
import urllib.error

sys.path.insert(0, str(Path(__file__).resolve().parent / "github"))
import retry_mac_jobs  # noqa: E402

NOTICE = "The job was not acquired by Runner of type hosted even after multiple attempts"


def run(**changes):
    return {"id": 1, "name": "Release", "event": "push", "status": "completed", "conclusion": "failure",
            "run_attempt": 1, "head_branch": "dev", "head_sha": "new", "html_url": "url",
            "head_repository": {"full_name": "owner/game", "owner": {"login": "owner"}}, **changes}


def job(**changes):
    return {"id": 10, "conclusion": "cancelled", "runner_name": "", "labels": ["macos-15"], **changes}


DONE = job(id=11, conclusion="success", runner_name="GitHub Actions 1", labels=["windows-latest"])
SKIPPED = job(id=12, conclusion="skipped", labels=["ubuntu-latest"])


class FakeGitHub:
    def __init__(self, runs, jobs, notices=(NOTICE,), pull_heads=(), refuse=False):
        self.all_runs, self.all_jobs, self.all_notices = runs, jobs, list(notices)
        self.pull_heads, self.refuse, self.rerun = list(pull_heads), refuse, []

    def runs(self, workflow, since):
        return self.all_runs if workflow == "release.yml" else []

    def jobs(self, run_id):
        return self.all_jobs

    def notices(self, job_id):
        return self.all_notices

    def open_pull_heads(self, owner, branch):
        return self.pull_heads

    def rerun_failed(self, run_id):
        if self.refuse:
            raise urllib.error.HTTPError("url", 403, "Forbidden", {}, None)
        self.rerun.append(run_id)


class RetryMacJobs(unittest.TestCase):
    def reran(self, runs, jobs, dry_run=False, **options):
        github = FakeGitHub(runs, jobs, **options)
        with contextlib.redirect_stdout(io.StringIO()):
            self.refused = retry_mac_jobs.retry(github, datetime.now(timezone.utc), dry_run)
        return github.rerun

    def test_mac_job_that_never_started(self):
        self.assertEqual(self.reran([run()], [DONE, job(), SKIPPED]), [1])

    def test_dry_run_reruns_nothing(self):
        self.assertEqual(self.reran([run()], [job()], dry_run=True), [])

    def test_real_failures_are_left_alone(self):
        failed_mac = job(conclusion="failure", runner_name="GitHub Actions 2")
        failed_linux = job(id=13, conclusion="failure", runner_name="GitHub Actions 3", labels=["ubuntu-22.04"])
        self.assertEqual(self.reran([run()], [failed_mac]), [])
        self.assertEqual(self.reran([run()], [job(), failed_linux]), [])

    def test_job_cancelled_by_hand(self):
        self.assertEqual(self.reran([run()], [job()], notices=["The run was canceled by @someone."]), [])

    def test_unfinished_passed_and_worn_out_runs(self):
        for changes in ({"status": "queued", "conclusion": None}, {"conclusion": "success"},
                        {"run_attempt": retry_mac_jobs.MAX_ATTEMPTS}):
            self.assertEqual(self.reran([run(**changes)], [job()]), [], changes)

    def test_only_the_newest_run_of_a_branch(self):
        newer = run(id=2, status="in_progress", conclusion=None)
        self.assertEqual(self.reran([newer, run()], [job()]), [])
        self.assertEqual(self.reran([run(id=2, head_branch="v1.0"), run()], [job()]), [2, 1])

    def test_pull_request_must_be_open_at_this_commit(self):
        pull = run(event="pull_request", head_branch="fix")
        self.assertEqual(self.reran([pull], [job()], pull_heads=["new"]), [1])
        self.assertEqual(self.reran([pull], [job()], pull_heads=["newer"]), [])
        self.assertEqual(self.reran([pull], [job()]), [])
        self.assertEqual(self.reran([{**pull, "head_repository": None}], [job()], pull_heads=["new"]), [])

    def test_refusal_is_reported(self):
        self.assertEqual(self.reran([run()], [job()], refuse=True), [])
        self.assertEqual(self.refused, 1)


if __name__ == "__main__":
    unittest.main()
