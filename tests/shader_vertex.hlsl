cbuffer Fixture : register(b0) { float4 transform; };
struct VertexOut {
    float4 pos:SV_POSITION;float4 obj:TEXCOORD0;float4 t1:TEXCOORD1;
    float3 t2:TEXCOORD2;float3 t3:TEXCOORD3;float3 nrm:TEXCOORD4;
    float3 world:TEXCOORD5;float3 view:TEXCOORD6;float2 uv:TEXCOORD7;
};
VertexOut main(uint id:SV_VertexID) {
    float2 p=id==0 ? float2(-1,-1) : id==1 ? float2(-1,3) : float2(3,-1);
    VertexOut o=(VertexOut)0;o.pos=float4(p,0.5,1);o.obj=float4(p,0,1);
    o.world=float3(p*transform.x+transform.yz,transform.w);o.nrm=float3(0,0,1);o.view=float3(0,0,1);
    return o;
}
