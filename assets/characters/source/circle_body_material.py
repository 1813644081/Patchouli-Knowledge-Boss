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

def emission_variables(material,cfg):
    assert material.ParentMaterialID==int(cfg['parent'],16)
    assert material.NumTextures==0 and not material.TexIDs
    variables={v.ID:v for v in material.ShaderVariables}
    emission=cfg['emission']
    intensity=variables[int(emission['intensity_parameter'],16)]
    color=variables[int(emission['color_parameter'],16)]
    assert len(variables)==2 and intensity.klass==0 and color.klass==2
    assert intensity.offset==16 and color.offset==20
    assert math.isfinite(emission['intensity']) and 0<emission['intensity']<=10
    assert len(emission['color_linear'])==3 and all(math.isfinite(v) and 0<=v<=1 for v in emission['color_linear'])
    return intensity,color

def build(toc,sdk,hash64):
    cfg=spec();mat_id=hash64(cfg['name']);tex_id=hash64(cfg['albedo'])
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
    tex.rawTex=b''.join(bytes(cfg['rgba'])*(max(1,size>>i)**2) for i in range(mips))
    assert t.Save()
    tex_parts=tuple(bytes(v) for v in (t.TocData,t.GpuData,t.StreamData))
    # Retain the old private texture byte-for-byte. Only the private material
    # changes; native bodies, geometry and physics are not part of this edit.
    e=sdk.TocEntry();e.FileID=mat_id;e.TypeID=sdk.MaterialID;e.IsCreated=True
    e.SetData((ROOT/cfg['emission_template']).read_bytes(),b'',b'',False)
    e.Load(True,False,True);m=e.LoadedData
    intensity,color=emission_variables(m,cfg)
    intensity.values=[cfg['emission']['intensity']]
    color.values=list(cfg['emission']['color_linear'])
    assert e.Save()
    mat_parts=tuple(bytes(v) for v in (e.TocData,e.GpuData,e.StreamData))
    return {(mat_id,sdk.MaterialID):mat_parts,(tex_id,sdk.TexID):tex_parts}

def validate(toc,sdk,hash64):
    cfg=spec()
    e=toc.GetEntry(hash64(cfg['name']),sdk.MaterialID);e.Load(True,False,True);m=e.LoadedData
    intensity,color=emission_variables(m,cfg)
    assert abs(intensity.values[0]-cfg['emission']['intensity'])<1e-6
    assert all(abs(a-b)<1e-6 for a,b in zip(color.values,cfg['emission']['color_linear']))
    e=toc.GetEntry(hash64(cfg['albedo']),sdk.TexID);e.Load(True,False,True);t=e.LoadedData
    assert (t.Width,t.Height,t.NumMipMaps,t.ArraySize,t.Format)==(64,64,7,1,'R8G8B8A8_UNORM')
    assert bytes(t.rawTex)==b''.join(bytes(cfg['rgba'])*(max(1,64>>i)**2) for i in range(7))
    return {'material':cfg['name'],'parent':cfg['parent'],'rgba':cfg['rgba'],'mips':7,
            'geometry_cutouts':True,'particle_material_removed_from_body':True,
            'native_emission':True,'emission_intensity':intensity.values[0],
            'emission_color_linear':list(color.values),'legacy_albedo_unused':True}
