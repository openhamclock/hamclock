#!/usr/bin/env python3
"""Write a date-stamped Markdown report of GitHub resource usage for the org or one repo."""

import json
import subprocess
import sys
from collections import defaultdict
from datetime import datetime, timezone
from pathlib import Path

ORG = "openhamclock"
LFS_FREE_GIB = 10.0
CACHE_LIMIT_GB = 10.0
REPO_SOFT_MB = 1024
REPO_HARD_MB = 5120
PRIVATE_STORAGE_MB = 500


def gh_json(endpoint: str, paginate: bool = False):
    cmd = ["gh", "api", endpoint]
    if paginate:
        cmd.append("--paginate")
    res = subprocess.run(cmd, capture_output=True, text=True, check=True)
    if not paginate:
        return json.loads(res.stdout)
    # gh --paginate concatenates one JSON object per page
    dec = json.JSONDecoder()
    out, idx = [], 0
    s = res.stdout.strip()
    while idx < len(s):
        obj, end = dec.raw_decode(s, idx)
        out.append(obj)
        idx = end
        while idx < len(s) and s[idx].isspace():
            idx += 1
    return out


def active_artifacts_bytes(org: str, repo: str) -> tuple[int, int]:
    count, total = 0, 0
    for page in gh_json(f"repos/{org}/{repo}/actions/artifacts?per_page=100", paginate=True):
        for a in page.get("artifacts", []):
            if not a.get("expired"):
                count += 1
                total += a.get("size_in_bytes", 0)
    return count, total


def main() -> None:
    repo_filter = sys.argv[1].removeprefix(f"{ORG}/") if len(sys.argv) > 1 else None
    now = datetime.now(timezone.utc)
    month_prefix = now.strftime("%Y-%m")
    # Hours elapsed in the current UTC month for converting GB-hours to avg GB.
    month_start = now.replace(day=1, hour=0, minute=0, second=0, microsecond=0)
    elapsed_hours = max((now - month_start).total_seconds() / 3600.0, 1.0)

    if repo_filter:
        repos = [gh_json(f"repos/{ORG}/{repo_filter}")]
        cache_info = gh_json(f"repos/{ORG}/{repo_filter}/actions/cache/usage")
        caches = [
            (
                cache_info.get("full_name", f"{ORG}/{repo_filter}"),
                cache_info.get("active_caches_count", 0),
                cache_info.get("active_caches_size_in_bytes", 0),
            )
        ]
    else:
        repos = [r for page in gh_json(f"orgs/{ORG}/repos?per_page=100", paginate=True) for r in page]
        caches = []
        for page in gh_json(f"orgs/{ORG}/actions/cache/usage-by-repository?per_page=100", paginate=True):
            for c in page.get("repository_cache_usages", []):
                caches.append((c["full_name"], c["active_caches_count"], c["active_caches_size_in_bytes"]))

    usage = gh_json(f"orgs/{ORG}/settings/billing/usage")
    items = [
        i for i in usage.get("usageItems", [])
        if i.get("date", "").startswith(month_prefix)
        and (repo_filter is None or i.get("repositoryName") == repo_filter)
    ]

    minutes_by_sku: dict[str, float] = defaultdict(float)
    lfs_storage_gbh = 0.0
    lfs_bw_gb = 0.0
    actions_storage_gbh = 0.0
    net_amount = 0.0
    for i in items:
        net_amount += float(i.get("netAmount", 0.0))
        sku = i.get("sku", "")
        qty = float(i.get("quantity", 0.0))
        if i.get("unitType") == "Minutes":
            minutes_by_sku[sku] += qty
        elif sku == "Git LFS storage":
            lfs_storage_gbh += qty
        elif sku == "Git LFS bandwidth":
            lfs_bw_gb += qty
        elif sku == "Actions storage":
            actions_storage_gbh += qty

    art_count, art_bytes = 0, 0
    for r in repos:
        c, b = active_artifacts_bytes(ORG, r["name"])
        art_count += c
        art_bytes += b

    total_minutes = sum(minutes_by_sku.values())
    all_public = all(not r.get("private") for r in repos)
    lfs_avg_gb = lfs_storage_gbh / elapsed_hours
    art_gb = art_bytes / (1024 ** 3)
    actions_avg_gb = actions_storage_gbh / elapsed_hours
    repos_sorted = sorted(repos, key=lambda r: r.get("size", 0), reverse=True)
    caches_sorted = sorted(caches, key=lambda c: c[2], reverse=True)

    scope_label = f"{ORG}/{repo_filter}" if repo_filter else f"{ORG} (org, {len(repos)} repos)"
    lines = [
        f"# GitHub Resource Usage: `{scope_label}`",
        "",
        f"Generated: `{now.strftime('%Y-%m-%d %H:%M UTC')}` | Billing month: `{month_prefix}` (~{elapsed_hours:.0f} hrs elapsed) | Net billed: **\\${net_amount:.2f}**",
        "",
        "## Summary",
        "",
        "| Resource | Current Value | Threshold | Notes |",
        "|---|---|---|---|",
        f"| **Actions minutes** | `{total_minutes:,.0f}` min | {'Unlimited (public)' if all_public else '2,000 min/mo (private Linux pool)'} | See breakdown below |",
        f"| **Git LFS storage** | ~`{lfs_avg_gb:.2f}` GB (`{lfs_storage_gbh:.2f}` GB-h) | `10 GiB` (GitHub Free) | {lfs_avg_gb / LFS_FREE_GIB * 100:.1f}% of free quota |",
        f"| **Git LFS bandwidth** | `{lfs_bw_gb:.2f}` GB | `10 GiB / mo` (GitHub Free) | {lfs_bw_gb / LFS_FREE_GIB * 100:.1f}% of monthly quota |",
        f"| **Actions artifacts (live)** | `{art_gb:.2f}` GB ({art_count} active) | {'Unlimited (public)' if all_public else f'{PRIVATE_STORAGE_MB} MB shared (private)'} | Month avg from billing: ~`{actions_avg_gb:.2f}` GB (`{actions_storage_gbh:,.1f}` GB-h) |",
        f"| **Actions cache (live)** | `{max((c[2] for c in caches_sorted), default=0) / (1024**3):.2f}` GB max repo | `{CACHE_LIMIT_GB:.0f}` GB / repo | Auto-evicts LRU & >7d idle |",
        f"| **Git repo size** | `{repos_sorted[0].get('size', 0) / 1024:.0f}` MB largest | ~`{REPO_SOFT_MB / 1024:.0f}` GB soft / `{REPO_HARD_MB / 1024:.0f}` GB hard | Excludes LFS objects |",
        "",
    ]

    if minutes_by_sku:
        lines += ["## Actions Minutes Breakdown", "", "| SKU | Minutes |", "|---|---:|"]
        for sku, mins in sorted(minutes_by_sku.items(), key=lambda kv: -kv[1]):
            lines.append(f"| {sku} | {mins:,.0f} |")
        lines.append("")

    if caches_sorted:
        lines += ["## Actions Cache by Repo", "", "| Repo | Caches | Size (GB) | % of 10 GB |", "|---|---:|---:|---:|"]
        for name, count, size in caches_sorted:
            gb = size / (1024 ** 3)
            lines.append(f"| `{name}` | {count} | {gb:.2f} | {gb / CACHE_LIMIT_GB * 100:.0f}% |")
        lines.append("")

    lines += ["## Repository Sizes", "", "| Repo | Visibility | Size (MB) |", "|---|---|---:|"]
    for r in repos_sorted:
        vis = "private" if r.get("private") else "public"
        lines.append(f"| `{r['name']}` | {vis} | {r.get('size', 0) / 1024:.0f} |")
    lines.append("")

    date_stamp = now.strftime("%Y-%m-%d")
    filename = f"gh-usage-{ORG}-{repo_filter}-{date_stamp}.md" if repo_filter else f"gh-usage-{ORG}-{date_stamp}.md"
    out_path = Path.cwd() / filename
    out_path.write_text("\n".join(lines), encoding="utf-8")
    print(f"Wrote {out_path}")


if __name__ == "__main__":
    main()
