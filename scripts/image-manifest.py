import datetime
import hashlib
import json
import os
import pathlib
import sys
import time

out = pathlib.Path(sys.argv[1])
asset = out / sys.argv[2]
values = dict(line.split("=", 1) for line in
              (out / "versions.lock").read_text().splitlines() if "=" in line)
digest = (out / (asset.name + ".sha256")).read_text().split()[0]
manifest = {
    "profile": "base",
    "board": "Orange Pi 3B V1.1.1",
    "userspace": "Debian 13 Trixie arm64",
    "hardware_status": "awaiting on-board verification",
    "source_commit": os.environ["GITHUB_SHA"],
    "runner": {"os": os.environ["RUNNER_OS"], "arch": os.environ["RUNNER_ARCH"]},
    "run": f"https://github.com/{os.environ['GITHUB_REPOSITORY']}/actions/runs/{os.environ['GITHUB_RUN_ID']}",
    "utc": datetime.datetime.now(datetime.timezone.utc).isoformat(),
    "duration_seconds": int(time.time()) - int(sys.argv[4]),
    "locked_inputs": values,
    "package_inventory_sha256": hashlib.sha256((out / "packages.tsv").read_bytes()).hexdigest(),
    "module_evidence": (out / "driver-evidence.txt").read_text().splitlines(),
    "asset": {"name": asset.name, "sha256": digest, "bytes": asset.stat().st_size,
              "raw_bytes": int(sys.argv[3])},
}
(out / "build-manifest.json").write_text(json.dumps(manifest, indent=2) + "\n")
