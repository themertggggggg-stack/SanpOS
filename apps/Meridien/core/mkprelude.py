import sys,os
files=['prelude.js']+[f for f in ['prelude2.js','prelude3.js','prelude4.js','prelude5.js','prelude6.js','prelude7.js'] if os.path.exists(f)]
src=[]
for f in files:
    t=open(f,encoding='utf-8').read().split('\n')
    src+= t[:-1] if t and t[-1]=='' else t
out=[]
for ln in src:
    e=ln.replace('\\','\\\\').replace('"','\\"')
    out.append('"%s\\n"'%e)
open('js_prelude.inc','w',encoding='utf-8').write('\n'.join(out)+'\n')
