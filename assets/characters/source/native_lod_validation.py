"""Validate serialized LOD references against the Build 25480438 renderer.

Independent of Blender/rigid_circle_mesh. Native Mesh ctor +0x50e1d3 reads
MeshInfo+0x24; unit creation +0x2cceb6 gates registration on flags & 0x193.
LOD ctor +0x3542c8 indexes the unit mesh array, and RenderWorld +0x1e6a16
resolves every referenced handle, including meshes that were never registered.
The rc.25 crash at +0x1e6f02 exposed that missing validation.
"""
import math
import struct

RENDER_REGISTRATION_MASK = 0x193


def u32(data, offset):
    if not 0 <= offset <= len(data)-4:
        raise ValueError(f'Unit read outside resource at {offset:#x}')
    return struct.unpack_from('<I', data, offset)[0]


def mesh_records(cpu):
    table = u32(cpu, 0x64)
    if not table:
        return []
    count = u32(cpu, table)
    if count > (len(cpu)-table-4)//8:
        raise ValueError('Mesh table exceeds resource')
    records = []
    for i in range(count):
        at = table+u32(cpu, table+4+4*i)
        if at < table+4+8*count or at+0x80 > len(cpu):
            raise ValueError('Mesh record exceeds resource')
        records.append({'index':i, 'offset':at, 'flags':u32(cpu, at+0x24),
                        'name':u32(cpu, at+0x28)})
    return records


def validate(cpu):
    meshes = mesh_records(cpu)
    table = u32(cpu, 0x30)
    if not table:
        return {'meshes':len(meshes), 'groups':0, 'references':0}
    count = u32(cpu, table)
    if count > (len(cpu)-table-4)//4:
        raise ValueError('LOD group table exceeds resource')
    checked = 0
    for group in range(count):
        at = table+u32(cpu, table+4+4*group)
        objects, levels = u32(cpu, at+12), u32(cpu, at+16)
        if objects+levels > (len(cpu)-at-20)//4:
            raise ValueError('LOD offsets exceed resource')
        for level in range(levels):
            record = at+u32(cpu, at+20+4*level)
            n = u32(cpu, record+8)
            if n > (len(cpu)-record-12)//4:
                raise ValueError('LOD mesh references exceed resource')
            if not all(math.isfinite(v) for v in struct.unpack_from('<2f',cpu,record)):
                raise ValueError('Nonfinite LOD threshold')
            for slot in range(n):
                index = u32(cpu, record+12+4*slot)
                if index >= len(meshes):
                    raise ValueError(f'LOD {group}/{level} mesh {index} is out of range')
                flags = meshes[index]['flags']
                if not flags & RENDER_REGISTRATION_MASK:
                    raise ValueError(f'LOD {group}/{level} references unregistered mesh {index}, flags={flags:#x}')
                checked += 1
    return {'meshes':len(meshes), 'groups':count, 'references':checked}
