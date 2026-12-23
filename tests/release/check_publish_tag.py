from pathlib import Path


workflow = Path(".github/workflows/arm32-uwp-full.yml").read_text(encoding="utf-8")
start = workflow.index("resolve_tag_commit()")
end = workflow.index("\n          }", start)
resolver = workflow[start:end]

for needle in (
    'git ls-remote "$repo_url" "refs/tags/$tag"',
    'git ls-remote "$repo_url" "refs/tags/$tag^{}"',
    'if [ -n "$peeled" ]',
    "printf '%s\\n' \"$peeled\"",
    "printf '%s\\n' \"$direct\"",
):
    if needle not in resolver:
        raise SystemExit(f"tag resolver missing: {needle}")

if workflow.count("tag_sha=$(resolve_tag_commit)") != 2:
    raise SystemExit("both pre-create and post-create tag checks must use the resolver")
if 'tag_sha=$(git ls-remote "$repo_url" "refs/tags/$tag^{}"' in workflow:
    raise SystemExit("direct peeled-only tag lookup remains")

print("publish tag resolver checks passed")
