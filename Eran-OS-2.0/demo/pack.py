from pathlib import Path
import ast,json,base64
base=Path(__file__).resolve().parent
src=base.parent/'desktop'
assets={p.stem:'data:image/'+('svg+xml' if p.suffix=='.svg' else 'png')+';base64,'+base64.b64encode(p.read_bytes()).decode() for p in (src/'assets').iterdir() if p.suffix in ('.svg','.png')}
icons=next(ast.literal_eval(n.value) for n in ast.parse((src/'eran.py').read_text()).body if isinstance(n,ast.Assign) and getattr(n.targets[0],'id','')=='ICONS')
out=base.parent/'out'
out.mkdir(exist_ok=True)
(out/'Eran-Afterglow.html').write_text((base/'preview.html').read_text().replace('__ASSETS__',json.dumps(assets)).replace('__ICONS__',json.dumps(icons)))
