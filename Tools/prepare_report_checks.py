"""Prepare file:// tests for headless Chromium in an isolated workspace."""
from pathlib import Path
import sys
import re
import shutil
import urllib.parse

root=Path(__file__).resolve().parents[1]
folder=Path(sys.argv[1]).resolve()
work=folder/"ReportCheck"
work.mkdir(exist_ok=True,parents=True)
# Copy only the test inputs. Keep browser output out of the working tree.
results=root/"Results"
original=(results/"index.html").read_text(encoding="utf-8")
script=(root/"Tools/check_report.js").read_text(encoding="utf-8-sig")
for name in ("Screens","Data"):
    shutil.copytree(results/name,work/name,dirs_exist_ok=True)
for name in ("CloudSpan.mp4","Walkway.mp4"):
    shutil.copyfile(results/name,work/name)
for k in re.findall(r'(?:href|src|poster)="([^"]+)"',original):
    if k.startswith('#'):
        assert 'id="'+k[1:]+'"' in original, k
    else:
        assert not urllib.parse.urlsplit(k).scheme and (results/k).resolve().is_file(), k
assert original.count('</body>')==1
(work/'index.html').write_text(original.replace('</body>','<script>'+script+'</script></body>'),encoding="utf-8")
wrapper="""<!doctype html><html lang="zh-CN"><meta charset="utf-8">
<style>body{margin:0;background:#ddd}iframe{border:0;background:#fff;display:block}</style>
<body><pre id="probe"></pre>
<script>
const sizes=[320,390,736,960,1366];
const output=[];
window.addEventListener('message', e=>{
 if(!e.data || typeof e.data.ok!=='boolean')return;
 output.push(e.data);
 if(output.length===sizes.length) document.getElementById('probe').textContent=JSON.stringify(output);
});
for(let w of sizes){
 const f=document.createElement('iframe');f.src='index.html#check';f.width=w;f.height=1000;document.body.appendChild(f)
}
</script></body></html>"""
(work/"validate.html").write_text(wrapper,encoding="utf-8")
for n,sec,w,h in [('phone','top',390,1440),('phone4','pass4',320,1450),('phone2','tuning',390,1440),
                  ('lower','tuning',1200,1530),('tablet','pass3',736,1380),('pass4','pass4',1280,840),('inspect','verify',1210,1200),
                  ('station','inspection',1290,860),('stationphone','inspection',320,1030)]:
    html='<!doctype html><html><meta charset="utf-8"><style>body{margin:0;background:#d9dfd7}iframe{border:0;display:block}</style><iframe src="index.html#'+sec+'" width="'+str(w)+'" height="'+str(h)+'"></iframe></html>'
    (work/(n+'.html')).write_text(html,encoding="utf-8")
print("OK: static links and QA copies")
