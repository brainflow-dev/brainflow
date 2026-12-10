"""Fetch release inputs from the matching successful GitHub Actions builds."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from urllib.parse import urlencode
from zipfile import ZipFile


def get_json(endpoint):
    return json.loads(subprocess.check_output(["gh", "api", endpoint]))


def fetch(workflow, platforms, repository, commit, ref):
    api = f"repos/{repository}/actions"
    query = urlencode({"head_sha": commit, "event": "push", "status": "success", "branch": ref})
    runs = get_json(f"{api}/workflows/{workflow}/runs?{query}")["workflow_runs"]
    run = next((r for r in runs if r["head_sha"] == commit and r["head_branch"] == ref
                and r["head_repository"]["full_name"] == repository), None)
    if run is None:
        raise RuntimeError(f"No successful {workflow} push build for {ref} at {commit}")
    artifacts = get_json(f"{api}/runs/{run['id']}/artifacts?per_page=100")["artifacts"]
    for platform in platforms:
        name = f"release-libs-{platform}"
        matches = [a for a in artifacts if a["name"] == name and not a["expired"]]
        if len(matches) != 1:
            raise RuntimeError(f"Expected one available {name} artifact in run {run['id']}")
        artifact = matches[0]
        with TemporaryDirectory() as temp:
            archive = Path(temp, "libs.zip")
            with archive.open("wb") as output:
                subprocess.run(["gh", "api", f"{api}/artifacts/{artifact['id']}/zip"],
                               stdout=output, check=True)
            digest = hashlib.sha256()
            with archive.open("rb") as stream:
                for block in iter(lambda: stream.read(1024 * 1024), b""):
                    digest.update(block)
            if artifact.get("digest") != "sha256:" + digest.hexdigest():
                raise RuntimeError(f"Digest mismatch for {name} in run {run['id']}")
            with ZipFile(archive) as files:
                files.extractall(Path(os.environ["GITHUB_WORKSPACE"], platform))


if __name__ == "__main__":
    for workflow, platforms in [("run_unix.yml", ("linux", "macos")),
                                ("run_windows.yml", ("win64", "win32"))]:
        fetch(workflow, platforms, os.environ["GITHUB_REPOSITORY"],
              os.environ["GITHUB_SHA"], os.environ["GITHUB_REF_NAME"])
