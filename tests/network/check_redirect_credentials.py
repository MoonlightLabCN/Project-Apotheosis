from pathlib import Path


patch = Path("wk-winuwp.patch").read_text(encoding="utf-8")
start = patch.index("client()->willSendRequestAsync")
end = patch.index("void ResourceHandle::curlDidReceiveData", start)
block = patch[start:end]

required = (
    "[this, isCrossOrigin, protectedThis = Ref { *this }]",
    "if (!isCrossOrigin && (!d->m_user.isEmpty() || !d->m_password.isEmpty()))",
)
for needle in required:
    if needle not in block:
        raise SystemExit(f"redirect credential guard missing: {needle}")

print("redirect credential guard present")
