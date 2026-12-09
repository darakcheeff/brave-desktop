#!/usr/bin/env python3
import os
import re
import subprocess
import sys


def main():
    out_dir = os.environ["OUT_DIR"]
    args_path = os.path.join(out_dir, "args.gn")
    with open(args_path, "r", encoding="utf-8") as f:
        txt = f.read()

    changed = False
    for env_name, gn_name in [
        ("BRAVE_SERVICES_KEY", "brave_services_key"),
        ("SERVICE_KEY_AICHAT", "service_key_aichat"),
    ]:
        val = os.environ.get(env_name, "").strip()
        if not val:
            print(f"WARN: {env_name} secret is empty!")
            continue
        pat = re.compile(rf'^{gn_name}\s*=\s*".*?"$', re.MULTILINE)
        new_line = f'{gn_name} = "{val}"'
        m = pat.search(txt)
        if m:
            if m.group(0) != new_line:
                txt = pat.sub(new_line, txt, count=1)
                changed = True
                print(f"Updated {gn_name} in args.gn (len={len(val)})")
            else:
                print(f"{gn_name} in args.gn is up-to-date (len={len(val)})")
        else:
            txt += "\n" + new_line + "\n"
            changed = True
            print(f"Appended {gn_name} to args.gn (len={len(val)})")

    if changed:
        with open(args_path, "w", encoding="utf-8") as f:
            f.write(txt)
        gn_bin = "gn"
        ws = os.environ.get("GITHUB_WORKSPACE", "")
        if ws and sys.platform.startswith("linux"):
            cand = os.path.join(ws, "src", "buildtools", "linux64", "gn")
            if os.path.exists(cand):
                gn_bin = cand
        subprocess.run([gn_bin, "gen", out_dir], check=True)
        print("Regenerated ninja files after updating service keys.")


if __name__ == "__main__":
    main()
