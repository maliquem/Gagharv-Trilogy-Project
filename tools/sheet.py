"""folha.py PASTA [colunas] [largura]: junta as fotos da pasta na ordem em que foram tiradas."""
import sys,glob,os
from PIL import Image
d=sys.argv[1]; c=int((sys.argv+[0,0])[2] or 3); w=int((sys.argv+[0,0,0])[3] or 520)
fs=sorted([f for f in glob.glob(d+'/*.png') if not f.endswith('_folha.png')],key=os.path.getmtime)
I=[Image.open(f).convert('RGB') for f in fs]; h=w*3//4
o=Image.new('RGB',(w*c,h*((len(I)+c-1)//c)))
for i,x in enumerate(I): o.paste(x.resize((w,h),Image.LANCZOS),(i%c*w,i//c*h))
o.save(d+'_folha.png'); print([os.path.basename(f) for f in fs])
