#!/usr/bin/env python3
"""Download exact, same-repository CI APKs; fail closed on missing provenance."""
import hashlib
import json
import os
from pathlib import Path
import subprocess
import time

def gh(*args):
    return subprocess.check_output(["gh", *args], text=True, timeout=180)

def api(path):
    return json.loads(gh("api", path))

def sha256(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()

def is_sha(value):
    return len(value) == 40 and all(c in "0123456789abcdef" for c in value)

def strip_ansi(value):
    # Skip CSI sequences, without interpreting or displaying control characters.
    result = []
    i = 0
    while i < len(value):
        if value.startswith("\x1b[", i):
            i += 2
            while i < len(value) and " " <= value[i] <= "?":
                i += 1
            if i < len(value) and "@" <= value[i] <= "~":
                i += 1
        else:
            result.append(value[i])
            i += 1
    return "".join(result)

def checkout_sha(log):
    # actions/checkout prints git log -1 --format='%H' then the checked-out SHA.
    # Limit to the first checkout, before any submodule/repository checkout.
    lines = strip_ansi(log).splitlines()
    for index, line in enumerate(lines):
        if "git log -1 --format" in line and "%H" in line:
            for following in lines[index+1:index+5]:
                for token in following.split():
                    candidate = token.strip("'")
                    if is_sha(candidate):
                        return candidate
            break
    raise RuntimeError("Cannot establish actual Android checkout SHA from build log")

def validate(run_id, head, source):
    if not (run_id.isascii() and run_id.isdigit()) or not all(is_sha(s) for s in (head, source)):
        raise ValueError("Provide numeric run IDs and full lowercase commit SHAs")

def download_variant(repo, variant, fixture_artifact=""):
    prefix = variant.upper()
    run_id, head, source = (os.environ[f"{prefix}_{name}"] for name in ("RUN","SHA","SOURCE_SHA"))
    validate(run_id, head, source)
    endpoint = f"repos/{repo}/actions/runs/{run_id}"
    required = {"fdroid-android-trial"} | ({fixture_artifact} if fixture_artifact else set())
    deadline = time.monotonic() + 3600
    while True:
        run = api(endpoint)
        if run["head_sha"] != head:
            raise RuntimeError(f"{variant}: run head SHA mismatch")
        if run.get("repository",{}).get("full_name") != repo:
            raise RuntimeError(f"{variant}: source run not in selected repository")
        jobs = api(endpoint+"/jobs?per_page=100")["jobs"]
        job = next((j for j in jobs if j["name"]=="android-build"), None)
        artifacts = api(endpoint+"/artifacts?per_page=100")["artifacts"]
        present = {a["name"]: a for a in artifacts if not a["expired"]}
        if required <= present.keys() and job and job["conclusion"]=="success":
            break
        if run["status"]=="completed" or time.monotonic() >= deadline:
            raise RuntimeError(f"{variant}: required artifacts or successful Android job unavailable")
        time.sleep(30)
    # Build logs contain ANSI escapes; capture them without writing to the terminal.
    log = gh("api", "--allow-escape-sequences", f"repos/{repo}/actions/jobs/{job['id']}/logs")
    actual = checkout_sha(log)
    if actual != source:
        raise RuntimeError(f"{variant}: actual Android checkout {actual}, expected {source}")
    destination = Path(variant+"-apk")
    gh("run","download",run_id,"-R",repo,"-n","fdroid-android-trial","-D",str(destination))
    apk = destination/"android-debug.apk"
    if not apk.is_file():
        raise FileNotFoundError(apk)
    provenance = {"run_id":run_id,"head_sha":head,"checkout_sha":actual,"event":run["event"],
                  "android_job_id":job["id"],"artifact_id":present["fdroid-android-trial"]["id"],
                  "apk_sha256":sha256(apk)}
    if fixture_artifact:
        gh("run","download",run_id,"-R",repo,"-n",fixture_artifact,"-D","fit-fixtures")
        provenance["fixture_artifact_id"] = present[fixture_artifact]["id"]
        provenance["fixtures"] = {str(p.relative_to("fit-fixtures")):sha256(p)
                                  for p in sorted(Path("fit-fixtures").rglob("*")) if p.is_file()}
    return provenance

def main():
    repo = os.environ["GITHUB_REPOSITORY"]
    out = Path("ui-evidence")
    out.mkdir(exist_ok=True)
    evidence = {}
    for variant in ("before","after"):
        evidence[variant] = download_variant(repo,variant,os.environ.get("FIXTURE_ARTIFACT","") if variant=="after" else "")
        (out/"builds.json").write_text(json.dumps(evidence,indent=2))

if __name__=="__main__":
    main()
