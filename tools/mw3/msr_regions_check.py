"""Checks every REX_ENTER_GLOBAL_LOCK..REX_LEAVE_GLOBAL_LOCK region in generated code is a pure CAS loop:
no calls, and no guest stores other than the stwcx./stdcx. compare-and-swap. Prints offenders.
usage: python -I tools/mw3/msr_regions_check.py <generated dir>
"""
import glob, os, re, sys
gen = sys.argv[1]
bad = total = 0
for path in sorted(glob.glob(os.path.join(gen, "*.cpp"))):
    lines = open(path, encoding="utf-8", errors="replace").read().split("\n")
    i = 0
    while i < len(lines):
        if "REX_ENTER_GLOBAL_LOCK" in lines[i]:
            total += 1
            start = i; probs = []
            j = i + 1
            while j < len(lines) and "REX_LEAVE_GLOBAL_LOCK" not in lines[j] and j - i < 400:
                l = lines[j]
                if re.search(r"\bsub_[0-9A-F]{8}\(|PPC_CALL|ctx\.lr\b.*=|REX_CALL", l): probs.append("call: " + l.strip())
                if re.search(r"REX_STORE_|__builtin_memcpy|memset", l): probs.append("store: " + l.strip())
                if "REX_ENTER_GLOBAL_LOCK" in l: probs.append("nested enter")
                if l.startswith("}"): probs.append("function end before leave"); break
                j += 1
            if probs:
                bad += 1
                print(f"{os.path.basename(path)}:{start+1}: {probs[:3]}")
            i = j
        i += 1
print(f"TOTAL {total} regions, {bad} not pure CAS loops")
