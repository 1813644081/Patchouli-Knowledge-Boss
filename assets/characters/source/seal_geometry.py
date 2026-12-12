"""Derive the two native rear-disc shapes from frozen rc.34 physics.

In Build 25480438 dynamic-to-keyframed bodies follow node 96, but the
separate local translation of the primitive was absent on every sampled
instance. Store both X offsets INSIDE each cooked hknpCapsuleShape.
The old authoring translation is zero, so it cannot be applied twice.
"""
import hashlib
import math
import struct
from circle_physics import circle_actors, validate, validate_koakuma
from hash_id import hash64

ROLES = {
    'patchouli': (33, 3.25, 'ec92e52b1306eada2288d1a7880fda64278a390105ad5c23fb2d5837b964bf84'),
    'koakuma': (25, 2.45, 'edcde441d8870e9aa656e4b2754e1c2fca6831d76bcbdac35b1985adcb4302c6'),
}
CAP = .20
# Relative to one actor in these two fixed resources, not general Havok offsets.
POS, DIM, CACHE, RADIUS, ENDS = 0x80, 0x98, 0xe0, 0x130, 0x180
ALLOWED = ((POS, 4), (DIM, 8), (CACHE, 8), (RADIUS, 4), (ENDS, 24))


def key(role):
    return hash64('codex/ring_warden/unit/' + role), hash64('physics')


def require(test, message):
    if not test:
        raise ValueError(message)


def digest(data):
    return hashlib.sha256(data).hexdigest()


def geometry(role, index):
    """Equal angles on the rim bound the grooves between adjacent columns.
    At the two ends avoid the old degenerate zero-length capsules. The 1 mm
    half-length changes the horizontal extent by less than a micrometre.
    """
    count, radius, _ = ROLES[role]
    distance = radius - CAP
    arc = math.acos(.001 / distance)
    angle = (index - count//2) * (arc / (count//2))
    x, h = distance * math.sin(angle), distance * math.cos(angle)
    return x, h, CAP


def actors(blob, role):
    count, radius, _ = ROLES[role]
    validate(blob, count)
    if role == 'koakuma':
        validate_koakuma(blob)
    for index, (number, a, b) in enumerate(circle_actors(blob, count)):
        row = bytes(blob[a:b])
        require(number == 30 + index and len(row) == 2736, 'unexpected seal actor layout')
        require(row[0xd0:0xd4] == b'SH  ' and row[0x10c:0x110] == b'DATA' and
                b'hknpCapsuleShape\0' in row, 'unexpected capsule type')
        require(row[:4] == row[0x4c:0x50] and struct.unpack_from('<3I', row, 0x38) == (1, 64, 2)
                and struct.unpack_from('<3f', row, 0xa0) == (0, 0, 1), 'unexpected primitive')
        yield index, a, row


def cache_key(role, row):
    data = row[:4] + row[RADIUS:RADIUS+4] + row[ENDS:ENDS+24]
    return hash64('codex/rear_circle_shape/baked/' + role + '/' + data.hex())


def bake(before, role):
    count, radius, source = ROLES[role]
    require(digest(before) == source, 'unrecognized input physics: ' + role)
    output = bytearray(before)
    for index, a, row in actors(before, role):
        original = (radius - .115) * (index - count//2) / (count//2)
        require(abs(struct.unpack_from('<f', row, POS)[0] - original) < .00001
                and struct.unpack_from('<f', row, ENDS)[0] == 0
                and struct.unpack_from('<f', row, ENDS+12)[0] == 0, 'not the original layout')
        x, h, r = geometry(role, index)
        struct.pack_into('<f', output, a + POS, 0.)
        struct.pack_into('<ff', output, a + DIM, r, 2*h)
        struct.pack_into('<f', output, a + RADIUS, r)
        struct.pack_into('<6f', output, a + ENDS, x, 0., h, x, 0., -h)
        struct.pack_into('<Q', output, a + CACHE, cache_key(role, output[a:a+len(row)]))
    return bytes(output)


def read_columns(blob, role):
    """Read only the stored geometry used by the physics engine."""
    columns = []
    for i, a, row in actors(blob, role):
        x, y, h, bx, by, bh = struct.unpack_from('<6f', row, ENDS)
        r, = struct.unpack_from('<f', row, RADIUS)
        require(x == bx and y == by == 0 and h == -bh and h > 0 and r > 0, 'invalid capsule')
        require(struct.unpack_from('<3f', row, POS) == (0, 0, 0), 'duplicate translation')
        require(struct.unpack_from('<2f', row, DIM) == (r, 2*h), 'desynchronized descriptor')
        require(struct.unpack_from('<Q', row, CACHE)[0] == cache_key(role, row), 'stale shape key')
        columns.append((x, h, r))
    return columns


def verify(blob, role, before=None):
    count, radius, source = ROLES[role]
    columns = read_columns(blob, role)
    restored = bytearray(blob)
    keys = set()
    for i, a, row in actors(blob, role):
        keys.add(row[CACHE:CACHE+8])
        x, h, r = columns[i]
        require(max(abs(v-w) for v, w in zip((x, h, r), geometry(role, i))) < .000001,
                'unexpected baked shape')
        require(math.hypot(x,h) + r <= radius + .000001, 'oversized seal')
        if before is not None:
            for at, length in ALLOWED:
                start = a + at
                restored[start:start+length] = before[start:start+length]
    require(len(keys) == len({x for x,_,_ in columns}) == count, 'overlapping shape identities')
    if before is not None:
        require(bytes(restored) == before and digest(before) == source, 'changed an unrelated byte')
        require(blob == bake(before, role), 'unexpected shape encoding')
    # The worst direction lies midway between rim caps. At any X the
    # vertical section is an interval containing Z=0, so there is no hole.
    angles = [math.atan2(x,h) for x,h,r in columns]
    half_gap = max(math.pi/2 - angles[-1], max(b-a for a,b in zip(angles,angles[1:])) / 2)
    d = radius - CAP
    inner = d * math.cos(half_gap) + math.sqrt(CAP**2 - (d * math.sin(half_gap))**2) - .000002
    require(inner > radius - .08 and all(0 < b[0]-a[0] < a[2]+b[2]
                for a,b in zip(columns,columns[1:])), 'gap across seal')
    return dict(role=role, count=count, unique_x=count, node=96, local_translation=0,
                nominal_radius_m=radius, guaranteed_radius_m=math.floor(inner*10000)/10000,
                maximum_rim_inset_mm=math.ceil((radius-inner)*1000), capsule_radius_m=CAP,
                original_except_shape_fields=before is not None, sha256=digest(blob))


def check_records(records, originals=None):
    report, keys = [], set()
    for role in ROLES:
        data, gpu, stream = records[key(role)]
        require(not gpu and not stream, 'unexpected external physics data')
        original = originals[key(role)][0] if originals is not None else None
        report.append(verify(data, role, original))
        for _, _, row in actors(data, role):
            keys.add(row[CACHE:CACHE+8])
    require(len(keys) == sum(v[0] for v in ROLES.values()), 'cross-role shape alias')
    return report


def apply(records):
    originals = {key(role): records[key(role)] for role in ROLES}
    changed = {}
    for role in ROLES:
        body, gpu, stream = originals[key(role)]
        changed[key(role)] = (bake(body, role), gpu, stream)
    report = check_records(changed, originals)
    records.update(changed)
    return report
