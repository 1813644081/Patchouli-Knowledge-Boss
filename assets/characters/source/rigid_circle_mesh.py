"""A native rigid mesh on scene node 96, in the same unit as its character.

The existing body draw sections and skin palettes are not extended. The new
mesh has its own stream and LOD group, derived from the retained native seal.
No second runtime unit, actor, entity or animation bone is created.
"""
import copy, math, struct
from collections import defaultdict

THICKNESS=.02  # metres, centred on the existing Physics/node plane


def point_key(p):
    return tuple(round(float(v),6) for v in p)


def thicken(circle,radius,source_radius,axes):
    """Keep both original cap windings; close only true outline edges."""
    from mathutils import Vector
    points=[];uv_sources=[];edges=defaultdict(list);front_area=0.;front_count=0
    half=THICKNESS*.5
    for tri in circle.Indices:
        p=[Vector((circle.VertexPositions[i][axes[0]]*radius/source_radius,0,
                   circle.VertexPositions[i][axes[1]]*radius/source_radius)) for i in tri]
        n=(p[1]-p[0]).cross(p[2]-p[0]);assert n.length>1e-10
        y=half if n.y>0 else -half
        cap=[Vector((v.x,y,v.z)) for v in p];points.extend(cap);uv_sources.extend(tri)
        if n.y>0:
            front_count+=1;front_area+=n.length*.5
            for i,j in ((0,1),(1,2),(2,0)):
                key=tuple(sorted((point_key(p[i]),point_key(p[j]))))
                edges[key].append((cap[i],cap[j],tri[i],tri[j]))
    assert front_count*2==len(circle.Indices)
    assert all(len(v) in (1,2) for v in edges.values()),'Non-manifold source outline'
    boundary=0
    for uses in edges.values():
        if len(uses)==2:
            a,b,*_=uses[0];c,d,*_=uses[1]
            assert point_key(a)==point_key(d) and point_key(b)==point_key(c)
            continue
        a,b,ai,bi=uses[0];aa=Vector((a.x,-half,a.z));bb=Vector((b.x,-half,b.z))
        points.extend((a,aa,bb,a,bb,b));uv_sources.extend((ai,ai,bi,ai,bi,bi));boundary+=1
    return points,uv_sources,{'thickness_m':THICKNESS,'front_triangles':front_count,
        'cap_triangles':len(circle.Indices),'boundary_edges':boundary,
        'side_triangles':boundary*2,'expected_volume_m3':front_area*THICKNESS}


def validate_solid(mesh):
    """Inspect the exported native triangles, independently of generation."""
    from mathutils import Vector
    edges=defaultdict(list);volume=0.;area=0.
    assert len(mesh.VertexPositions)==len(mesh.Indices)*3
    ys=[p[1] for p in mesh.VertexPositions]
    assert abs(min(ys)+THICKNESS/2)<1e-6 and abs(max(ys)-THICKNESS/2)<1e-6
    caps=sides=0
    for tri in mesh.Indices:
        p=[Vector(mesh.VertexPositions[i]) for i in tri]
        cross=(p[1]-p[0]).cross(p[2]-p[0]);assert cross.length>1e-10
        normal=cross.normalized()
        assert all(normal.dot(Vector(mesh.VertexNormals[i]))>.999 for i in tri)
        volume+=p[0].dot(p[1].cross(p[2]))/6
        if max(v.y for v in p)-min(v.y for v in p)<1e-6:
            assert normal.y*p[0].y>0;caps+=1
            if normal.y>0:area+=cross.length/2
        else:sides+=1
        keys=[point_key(v) for v in p];assert len(set(keys))==3
        for a,b in ((0,1),(1,2),(2,0)):
            edges[tuple(sorted((keys[a],keys[b])))].append((keys[a],keys[b]))
    assert all(len(v)==2 and v[0]==tuple(reversed(v[1])) for v in edges.values()),'Open or inverted native surface'
    assert caps==1176 and sides>0 and volume>0
    assert abs(volume-area*THICKNESS)<max(1e-6,volume*1e-4)
    return {'thickness_m':THICKNESS,'caps':caps,'sides':sides,'closed_oriented_edges':len(edges),'volume_m3':volume}


def groups(blob):
    count=struct.unpack_from('<I',blob)[0]
    assert 0<count<16
    offsets=list(struct.unpack_from(f'<{count}I',blob,4))
    assert offsets[0]==4+4*count and offsets==sorted(set(offsets))
    assert offsets[-1]<len(blob)
    return [bytes(blob[a:b]) for a,b in zip(offsets,offsets[1:]+[len(blob)])]


def append_group(blob,template,mesh,node,radius,name):
    # Verify the pinned back_circle native LOD layout before deriving a group.
    source=groups(template);assert len(source)==1
    source=source[0]
    assert struct.unpack_from('<5I',source)==(3,0x0c5bc110,0,1,1)
    level,obj=struct.unpack_from('<2I',source,20)
    assert (level,obj)==(28,48)
    assert struct.unpack_from('<ffIII',source,level)==(1.,0.,2,0,1)
    bounds=bytearray(source[obj:obj+44]);assert len(bounds)==44
    assert struct.unpack_from('<IfIi',bounds,28)==(0,1.,0,-1)
    struct.pack_into('<7fI',bounds,0,-radius,-.02,-radius,radius,.02,radius,
                     math.sqrt(2*radius*radius+.0004),node)
    group=struct.pack('<7IffII',3,name,0,1,1,28,44,100.,0.,1,mesh)+bounds
    old=groups(blob);all_groups=old+[group]
    offsets=[];cursor=4+4*len(all_groups)
    for g in all_groups:offsets.append(cursor);cursor+=len(g)
    out=struct.pack('<I',len(all_groups))+struct.pack(f'<{len(offsets)}I',*offsets)+b''.join(all_groups)
    out+=bytes(-len(out)%16)
    assert groups(out)[:-1]==old
    return bytearray(out)


def attach(data,source,circle,node,radius,source_radius,axes,material,um,hash32):
    from mathutils import Vector
    mesh=copy.deepcopy(circle)
    mesh.MeshInfoIndex=len(data.MeshInfoArray)
    mesh.MeshID=hash32(b'patchouli_rear_circle_rigid')
    mesh.LodIndex=-1;mesh.DEV_BoneInfoIndex=-1;mesh.DEV_BoneInfo=None
    mesh.DEV_Transform=data.TransformInfo.TransformMatrices[node].ToBlenderMatrix()
    # Coordinates remain local to node 96, with the new thickness centred
    # on its existing plane. Preserve glyph cut-outs; add outline sidewalls.
    points,corners,solid=thicken(circle,radius,source_radius,axes)
    mesh.VertexPositions=[list(p) for p in points]
    mesh.VertexNormals=[];mesh.VertexTangents=[];mesh.VertexBiTangents=[]
    for i in range(0,len(points),3):
        a,b,c=points[i:i+3];t=(b-a).normalized();n=(b-a).cross(c-a).normalized()
        assert n.length>.99
        mesh.VertexNormals.extend([list(n)]*3)
        mesh.VertexTangents.extend([list(t)]*3);mesh.VertexBiTangents.extend([list(n.cross(t))]*3)
    mesh.VertexColors=[];mesh.VertexWeights=[];mesh.VertexBoneIndices=[]
    mesh.VertexUVs=[[list(uv[i]) for i in corners] for uv in circle.VertexUVs]
    mesh.Indices=[[i,i+1,i+2] for i in range(0,len(points),3)]
    section=um.RawMaterialClass();section.MatID=str(material)
    section.ShortID=hash32(b'patchouli_rear_circle_surface');section.StartIndex=0;section.NumIndices=len(corners)
    mesh.Materials=[section]
    info=copy.deepcopy(source.MeshInfoArray[source.DEV_MeshInfoMap[circle.MeshInfoIndex]])
    info.MeshID=mesh.MeshID;info.TransformIndex=info.unk3=node;info.LodIndex=-1
    info.StreamIndex=len(data.StreamInfoArray)
    # Mesh-local bounds and LOD object bounds both enclose the full disc.
    # The final word is NOT padding. Build 25480438 copies MeshInfo+0x24
    # into Mesh+0xd8; flags & 0x193 gates registration with RenderWorld.
    # A LOD reference to flags=0 leaves the mesh handle at 0x00ffffff.
    # Preserve the native render template's flags when replacing its bounds.
    render_flags=struct.unpack_from('<I',info.unk2,28)[0]
    assert render_flags==9, 'Pinned native seal render flags changed'
    info.unk2=bytearray(struct.pack('<7fI',-radius,-.02,-radius,radius,.02,radius,
                                  math.sqrt(2*radius*radius+.0004),render_flags))
    info.Sections[0].VertexOffset=info.Sections[0].IndexOffset=0
    stream=copy.deepcopy(source.StreamInfoArray[0])
    stream.Components=[c for c in stream.Components if c.Type not in (6,7)]
    stream.NumComponents=len(stream.Components);stream.VertexStride=sum(c.GetSize() for c in stream.Components)
    data.StreamInfoArray.append(stream);data.MeshInfoArray.append(info)
    data.DEV_MeshInfoMap.append(mesh.MeshInfoIndex);data.RawMeshes.append(mesh)
    data.UnreversedLODGroupListData=append_group(data.UnreversedLODGroupListData,
        source.UnreversedLODGroupListData,mesh.MeshInfoIndex,node,radius,mesh.MeshID)
    return {'mesh_index':mesh.MeshInfoIndex,'node':node,'stream':info.StreamIndex,
            'vertices':len(points),'triangles':len(mesh.Indices),'skinned':False,
            'native_lod_group_added':True,'radius':radius,'solid':solid}


def validate(unit,node,radius,material):
    candidates=[m for m in unit.RawMeshes if any(int(s.MatID)==material for s in m.Materials)]
    assert len(candidates)==1
    m=candidates[0];info=unit.MeshInfoArray[unit.DEV_MeshInfoMap[m.MeshInfoIndex]]
    stream=unit.StreamInfoArray[info.StreamIndex]
    assert info.TransformIndex==info.unk3==node and info.LodIndex==m.LodIndex==-1
    assert not m.VertexBoneIndices and not any(c.Type in (6,7) for c in stream.Components)
    assert len(m.Materials)==1
    validate_solid(m)
    for axis in (0,2):assert abs(max(abs(p[axis]) for p in m.VertexPositions)-radius)<.0001
    assert abs(max(abs(p[1]) for p in m.VertexPositions)-THICKNESS/2)<1e-6
    bounds=struct.unpack('<7fI',bytes(info.unk2))
    assert bounds[7]==9, 'Rear circle is not registered for native rendering'
    assert all(bounds[i]<=p[i]<=bounds[i+3] for p in m.VertexPositions for i in range(3))
    g=groups(unit.UnreversedLODGroupListData)[-1]
    assert struct.unpack_from('<7IffII',g)==(3,info.MeshID,0,1,1,28,44,100.,0.,1,m.MeshInfoIndex)
    assert struct.unpack_from('<I',g,44+28)[0]==node
    assert g[44:44+28]==bytes(info.unk2)[:28]
    assert not any(g[88:])
    return m
