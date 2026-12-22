"""Prova da sobra: japonês que o extrator não pega, em todos os arquivos.
Uso: python -X utf8 -I tools/ed3/leftover.py 0,1,2,12   pacotes (dividir em processos; o 13 leva mais de 1 minuto)
     python -X utf8 -I tools/ed3/leftover.py exe | outros
"""
import re
import sys
from pathlib import Path

sys.path.insert(0, str(Path(__file__).resolve().parent))
import ed3fmt as F  # noqa: E402

# trecho com 3 letras ou mais em CP932 ou meia largura; W separa japonês de verdade do ruído das imagens
S=re.compile(rb'(?:[\x82\x83][\x40-\xf2]|[\x88-\x9f\xe0-\xea][\x40-\x7e\x80-\xfc]|\x81[\x40-\x5b]|[\xa1-\xdf]){3,}')
W=re.compile('です|ます|した|ない|から|して|てい|った|こと|する|ので|れる|この|その|さん|ある|いる|だよ|だな|ドル|ール|ット|ラン|リス|ュリ|イル|キー|定|設|名|城|村|町')
def scan(b):
    for m in S.finditer(b):
        for z in(0,1):
            try: t=F.falcom_text.decode(m[0][z:])
            except Exception: continue
            if len(F.JP.findall(t))>=3 and W.search(t) and len(set(t))>3: yield m.start()+z,t; break
def main(a):
    if a=='outros':
        for p in sorted([*F.GAME.rglob('*'),*(F.ROOT/'work/discs/ed3').rglob('*')]):
            if p.is_file() and p.suffix.upper() not in('.DAT','.WAV') and p.name!='Ed3_win.exe':
                b=p.read_bytes(); h=[t for _,t in scan(b)]
                try: u=re.findall('[ぁ-んァ-ヶ一-龠]{3,}',b.decode('utf-16-le','ignore'))+re.findall('[ぁ-んァ-ヶ一-龠]{3,}',b[1:].decode('utf-16-le','ignore'))
                except Exception: u=[]
                u=[t for t in u if re.search('[ぁ-んァ-ヶ]{2,}',t)]
                if h or u: print(p.relative_to(F.ROOT),len(b),'cp932:',len(h),h[:6],'utf16:',len(u),u[:6])
        return
    if a=='exe':
        b=(F.GAME/'Ed3_win.exe').read_bytes(); have={}
        for x,s,_ in F.exe_strings(b): have.update(dict.fromkeys(range(x-F.BASE,x-F.BASE+len(s))))
        for o,t in scan(b):
            if o not in have: print(hex(o+F.BASE),t[:60])
        print('utf16',re.findall('[ぁ-んァ-ヶ一-龠ー]{3,}',b[0x5d000:].decode('utf-16-le','ignore'))[:20]); return
    for k in map(int,a.split(',')):
        tot=0
        try: es=F.lbdat.read(F.pack_path(F.GAME,k))
        except ValueError as x: print(k,x); continue
        for n,e in enumerate(es):
            if not e: continue
            try: b=F.lbdat.unpack(e)[0]
            except Exception: b=e
            kd=F.kind_of(b,k<<12|n)
            if kd:
                c=bytearray(b)
                for u in F.units(b,kd): c[u.start:u.end]=bytes(u.end-u.start)
                b=bytes(c)
            for o,t in scan(b):
                tot+=1
                if kd or len(re.findall('[ぁ-ん]',t))>=6 and len(set(t))>7: print(f'{k}/{n} {kd} {len(b)} @{o:04x} {t[:50]}')
        print('DT',k,'suspeitos brutos',tot,flush=True)
main(sys.argv[1])
