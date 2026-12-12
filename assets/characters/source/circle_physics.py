"""Keep rear-circle hit actors driven by the character's scene graph.

Build 25480438's actor type table resolves 0x5395a0f8 to dynamic (2),
0x937a5a10 to keyframed (1). The latter is already used by the native
body hit actors. Only the type word of actors on the circle node changes;
names, shapes, collision filters, enable flags, and Health remain untouched.
"""
import struct

CIRCLE_NODE_HASH=0x51863b04
DYNAMIC_TYPE=0x5395a0f8
KEYFRAMED_TYPE=0x937a5a10


def actor_ranges(blob):
    if len(blob)<0x58: raise ValueError('Truncated physics resource')
    ar=blob.index(b'AR  ')
    count=struct.unpack_from('<I',blob,ar+4)[0]
    if not 0<count<=256: raise ValueError('Invalid actor count')
    offsets=struct.unpack_from(f'<{count}I',blob,ar+8)
    end=struct.unpack_from('<I',blob,0x50)[0]
    if not ar+8+4*count<=ar+offsets[0]<end<=len(blob): raise ValueError('Invalid actor table')
    starts=[ar+v for v in offsets]
    if starts!=sorted(set(starts)): raise ValueError('Unordered actor table')
    ranges=list(zip(starts,starts[1:]+[end]))
    if any(b-a<0x50 for a,b in ranges): raise ValueError('Truncated actor')
    return ranges


def circle_actors(blob,expected):
    ranges=actor_ranges(blob)
    found=[(i,a,b) for i,(a,b) in enumerate(ranges)
           if struct.unpack_from('<I',blob,a+8)[0]==CIRCLE_NODE_HASH]
    if len(found)!=expected: raise ValueError(f'Circle actor count {len(found)} != {expected}')
    names=[struct.unpack_from('<I',blob,a)[0] for _,a,_ in found]
    if len(names)!=len(set(names)): raise ValueError('Duplicate circle actor names')
    return found


def repair(blob,expected):
    result=bytearray(blob)
    for _,a,_ in circle_actors(blob,expected):
        if struct.unpack_from('<I',blob,a+4)[0]!=DYNAMIC_TYPE:
            raise ValueError('Unexpected baseline circle actor type')
        struct.pack_into('<I',result,a+4,KEYFRAMED_TYPE)
    validate(result,expected)
    return bytes(result)


def validate(blob,expected):
    found=circle_actors(blob,expected)
    if any(struct.unpack_from('<I',blob,a+4)[0]!=KEYFRAMED_TYPE for _,a,_ in found):
        raise ValueError('Rear-circle actors must be keyframed, not dynamic')
    return {'keyframed_circle_actors':len(found),'actor_type':hex(KEYFRAMED_TYPE),
            'type_word_offsets':[a+4 for _,a,_ in found]}


def repair_koakuma_head(block):
    """The old head cloned the dynamic seal profile. Preserve the capsule."""
    if len(block)!=2736 or struct.unpack_from('<III',block)!=(0x9ee59dd7,DYNAMIC_TYPE,0x8c5570c9):
        raise ValueError('Unexpected Koakuma head actor')
    result=bytearray(block)
    struct.pack_into('<I',result,4,KEYFRAMED_TYPE)
    return result

def validate_koakuma(blob):
    parts=actor_ranges(blob)
    if len(parts)!=56:raise ValueError('Koakuma actor count')
    rows=[struct.unpack_from('<III',blob,a) for a,b in parts]
    if len({r[0] for r in rows})!=56 or any(r[1]!=KEYFRAMED_TYPE for r in rows):
        raise ValueError('Koakuma requires 56 distinct keyframed actors')
    if rows[-1]!=(0x9ee59dd7,KEYFRAMED_TYPE,0x8c5570c9):
        raise ValueError('Koakuma head identity')
    validate(blob,25)
    return len(rows)

def validate_scope(before,after,expected):
    """Independent byte comparison: only 4-byte type words may differ."""
    if len(before)!=len(after): raise ValueError('Physics resource size changed')
    restored=bytearray(after)
    report=validate(after,expected)
    for at in report['type_word_offsets']:
        if struct.unpack_from('<I',before,at)[0]!=DYNAMIC_TYPE:
            raise ValueError('Unexpected frozen baseline type')
        restored[at:at+4]=before[at:at+4]
    if bytes(restored)!=before: raise ValueError('Change outside circle actor type words')
    return {**report,'shapes_names_filters_flags_and_other_actors_exact':True,
            'changed_bytes':sum(a!=b for a,b in zip(before,after))}
