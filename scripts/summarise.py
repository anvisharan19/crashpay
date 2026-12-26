"""Joins the parts of a crash campaign into results/crash_campaign.json and prints a table."""
import json
import sys
from collections import Counter, defaultdict
from pathlib import Path

parts = [json.loads(Path(p).read_text()) for p in sys.argv[1:]]
runs = [run for part in parts for run in part["runs"]]
versions = ["crashpay", "simple"]


def group(scenario):
    crash, network = scenario["crash"], scenario["network"]
    if crash == "none":
        return "Network fault only"
    where = "Killed at a random moment" if crash.startswith("RANDOM") else (
        "Bank A killed at a chosen point" if crash.startswith("A_") else "Bank B killed at a chosen point")
    return where + (", plus a network fault" if network != "none" else "")


table = defaultdict(lambda: {v: [0, 0] for v in versions})
summary = {}
for version in versions:
    mine = [r for r in runs if r["version"] == version]
    failed = [r for r in mine if not r["passed"]]
    summary[version] = {
        "scenarios": len(mine),
        "failed": len(failed),
        "payments": sum(r["scenario"]["payments"] for r in mine),
        "runs_where_a_process_was_killed": sum(r["crash_landed"] for r in mine),
        "runs_with_each_problem": Counter(k for r in failed for k in {p["kind"] for p in r["problems"]}),
        "failed_seeds": [r["scenario"]["seed"] for r in failed],
    }
    for r in mine:
        cell = table[group(r["scenario"])][version]
        cell[0] += not r["passed"]
        cell[1] += 1
audits_passed = all(p["audit"]["passed"] for p in parts)

print(f"{'What went wrong':52}{'CrashPay failed':20}Simple version failed")
for name, row in sorted(table.items()):
    print(f"{name:52}" + "".join(f"{f'{a} of {b}':20}" for a, b in (row[v] for v in versions)))
print(json.dumps(summary["crashpay"], indent=2))
print(json.dumps({k: v for k, v in summary["simple"].items() if k != "failed_seeds"}, indent=2))
print("Full audit of both banks passed on every copy:", audits_passed)

Path("results/crash_campaign.json").write_text(json.dumps(
    {"summary": summary, "by_fault": table, "audits_passed": audits_passed}, indent=2) + "\n", newline="\n")
sys.exit(0 if audits_passed and summary["crashpay"]["failed"] == 0 else 1)
