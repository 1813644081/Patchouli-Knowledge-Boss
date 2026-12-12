"""Visual-only Koakuma exit. Payload identity is separate from resource key.
The original art is already part of the controlled input. Derive from its
verified final Unit. Never add its Physics or ragdoll under the visual ID.
"""
import hashlib, struct
from hash_id import hash64

LIVE='codex/ring_warden/unit/koakuma'
EXIT='codex/ring_warden/effect/koakuma_exit'
LIVE_ID=hash64(LIVE)
EXIT_ID=hash64(EXIT)
UNIT=hash64('unit')
PHYSICS=hash64('physics')
RAGDOLL=0x1d59bd6687db6b33

def add(records):
    assert all(k[0]!=EXIT_ID for k in records),'exit ID collision'
    payload=records[LIVE_ID,UNIT]
    # This Unit type is addressed by the archive TOC. Its two references
    # point to the shared animation graph, never to the source unit itself.
    assert len(payload[0])==64724 and len(payload[1])==22605056 and not payload[2]
    assert struct.pack('<Q',LIVE_ID) not in payload[0]
    records[EXIT_ID,UNIT]=payload
    return verify(records)

def verify(records):
    assert {k for k in records if k[0]==EXIT_ID}=={(EXIT_ID,UNIT)}
    assert (LIVE_ID,PHYSICS) in records and (LIVE_ID,RAGDOLL) in records
    assert records[LIVE_ID,UNIT]==records[EXIT_ID,UNIT]
    return {'name':EXIT,'id':f'{EXIT_ID:016x}','copied_unit_only':True,'physics':False,
            'ragdoll_profile':False,'source':LIVE,'sha256':[hashlib.sha256(v).hexdigest() for v in records[EXIT_ID,UNIT]]}
