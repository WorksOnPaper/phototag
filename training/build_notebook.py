"""cells.py -> a notebook for Colab, and all of its code in one file for a dry run on a PC

    build_notebook.py v3        writes v3/camera-tags-v3.ipynb and v3/run_all.py
"""
import os,re,sys,nbformat as nf
v=sys.argv[1]; os.chdir(os.path.join(os.path.dirname(os.path.abspath(__file__)),v))
s=open('cells.py',encoding='utf-8').read(); p=re.split(r'^#%%( md)?\n',s,flags=re.M)[1:]; nb=nf.v4.new_notebook()
for i in range(0,len(p),2): nb.cells.append(nf.v4.new_markdown_cell(p[i+1].strip()) if p[i] else nf.v4.new_code_cell(p[i+1].strip()))
nb.metadata={'accelerator':'GPU','colab':{'provenance':[],'gpuType':'T4'},'kernelspec':{'name':'python3','display_name':'Python 3'}}
nf.validate(nb); nf.write(nb,f'camera-tags-{v}.ipynb'); open('run_all.py','w',encoding='utf-8').write('\n'.join(p[i+1] for i in range(0,len(p),2) if not p[i]))
