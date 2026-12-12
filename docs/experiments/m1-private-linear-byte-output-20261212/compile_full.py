from pathlib import Path
import json,subprocess
r=Path(__file__).resolve().parent;p=json.loads((r/'FULL-COMPONENT-PLAN.json').read_text())
for command in [p['compile_argv'],p['link_argv']]:subprocess.run(command,cwd=p['build'],check=True)
