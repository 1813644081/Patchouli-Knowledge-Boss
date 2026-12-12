"""Private rear-circle material with the pinned game's native emission shader.

Only private new resources are written. Existing body/effect materials and their
textures stay byte-identical. The original circle's cut-outs are geometry, so
an opaque surface needs no transparency shader or alpha mask.
"""
import json, math, struct
from pathlib import Path

ROOT=next(p for p in Path(__file__).resolve().parents if (p/'assets/materials/rear_circle_body.json').is_file())
SPEC=ROOT/'assets/materials/rear_circle_body.json'

def spec():return json.loads(SPEC.read_text(encoding='utf8'))

def maps(cfg):
    items=cfg['surface_maps']
    assert set(items)=={'normal','base','emission'}
    assert items['base']['name']==cfg['albedo'] and items['base']['rgba']==cfg['rgba']
    assert len(set(v['name'] for v in items.values()))==3
    return {int(v['slot'],16):v for v in items.values()}

def surface(material,cfg,hash64,assign=False):
    assert material.ParentMaterialID==int(cfg['parent'],16)
    slots=maps(cfg)
    assert material.NumTextures==3 and set(material.TexUnks)==set(slots)
    ids=[hash64(slots[key]['name']) for key in material.TexUnks]
    if assign:material.TexIDs=ids
    assert material.TexIDs==ids
    variables={v.ID:v for v in material.ShaderVariables}
    assert len(variables)==17
    for key,value in cfg['overrides'].items():
        v=variables[int(key,16)]
        assert v.klass==0 and math.isfinite(value)
        if assign:v.values=[value]
        assert abs(v.values[0]-value)<1e-6
    intensity=variables[int(cfg['emission']['intensity_parameter'],16)]
    assert intensity.offset==76 and 0<intensity.values[0]<=10
    assert abs(intensity.values[0]-cfg['emission']['intensity'])<1e-6
    return intensity.values[0]

def pixels(rgba):
    assert len(rgba)==4 and all(0<=v<=255 for v in rgba)
    return b''.join(bytes(rgba)*(max(1,64>>i)**2) for i in range(7))

def build(toc,sdk,hash64):
    cfg=spec();mat_id=hash64(cfg['name'])
    e=toc.GetEntry(int(cfg['template_material'],16),sdk.MaterialID);e.Load(True,False,True)
    m=e.LoadedData
    assert m.ParentMaterialID==int(cfg['albedo_template_parent'],16)
    slot=m.TexUnks.index(int(cfg['albedo_slot'],16))
    t=toc.GetEntry(m.TexIDs[slot],sdk.TexID);t.Load(True,False,True)
    tex=t.LoadedData
    assert tex.Format=='R8G8B8A8_UNORM' and tex.ArraySize==1
    header=bytearray(tex.ddsHeader);size=cfg['size'];mips=cfg['mips']
    assert size==64 and mips==7 and all(0<=v<=255 for v in cfg['rgba'])
    # DDS_HEADER: flags, height, width, pitch, mip count, caps. Keep the
    # template DX10 resource/format/alpha-mode metadata and native serializer.
    struct.pack_into('<4I',header,8,0x2100f,size,size,size*4)
    struct.pack_into('<I',header,28,mips)
    struct.pack_into('<I',header,108,0x401008)
    tex.ddsHeader=header
    # This SDK texture is a format donor only. Every exported ID is private.
    result={}
    for item in maps(cfg).values():
        tex.rawTex=pixels(item['rgba'])
        assert t.Save()
        result[hash64(item['name']),sdk.TexID]=tuple(bytes(v) for v in (t.TocData,t.GpuData,t.StreamData))
    e=sdk.TocEntry();e.FileID=mat_id;e.TypeID=sdk.MaterialID;e.IsCreated=True
    e.SetData((ROOT/cfg['emission_template']).read_bytes(),b'',b'',False)
    e.Load(True,False,True)
    surface(e.LoadedData,cfg,hash64,assign=True)
    assert e.Save()
    result[mat_id,sdk.MaterialID]=tuple(bytes(v) for v in (e.TocData,e.GpuData,e.StreamData))
    return result

def validate(toc,sdk,hash64):
    cfg=spec()
    e=toc.GetEntry(hash64(cfg['name']),sdk.MaterialID);e.Load(True,False,True)
    intensity=surface(e.LoadedData,cfg,hash64)
    for item in maps(cfg).values():
        e=toc.GetEntry(hash64(item['name']),sdk.TexID);e.Load(True,False,True);t=e.LoadedData
        assert (t.Width,t.Height,t.NumMipMaps,t.ArraySize,t.Format)==(64,64,7,1,'R8G8B8A8_UNORM')
        assert bytes(t.rawTex)==pixels(item['rgba'])
    return {'material':cfg['name'],'parent':cfg['parent'],'maps':cfg['surface_maps'],'mips':7,
            'geometry_cutouts':True,'particle_material_removed_from_body':True,
            'native_emission':True,'emission_intensity':intensity,'runtime_tested':False}
