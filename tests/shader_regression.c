/* Executes the actual production DXBC offscreen on D3D11's software renderer.
 * Creates no window and does not access the game or play audio. */
#define COBJMACROS
#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <d3d11.h>
#include <math.h>
#include <stdio.h>
#include <stdint.h>
#include <stdlib.h>
#define CHECK(x) do {HRESULT r=(x);if (FAILED(r)) {fprintf(stderr,"D3D failure %s:%d: %08lx\n",__FILE__,__LINE__,(unsigned long)r);exit(1);}} while (0)
#define REQUIRE(x) do {if (!(x)) {fprintf(stderr,"FAIL %s:%d: %s\n",__FILE__,__LINE__,#x);exit(1);}} while (0)
static void *load(const wchar_t *path,size_t *size)
{
    FILE *f=_wfopen(path,L"rb");REQUIRE(f);REQUIRE(!fseek(f,0,SEEK_END));long n=ftell(f);REQUIRE(n>0);
    rewind(f);void *data=malloc((size_t)n);REQUIRE(data && fread(data,1,(size_t)n,f)==(size_t)n);fclose(f);*size=(size_t)n;return data;
}
int main(void)
{
    ID3D11Device *device=NULL;ID3D11DeviceContext *context=NULL;D3D_FEATURE_LEVEL level;
    const D3D_FEATURE_LEVEL required=D3D_FEATURE_LEVEL_11_0;
    CHECK(D3D11CreateDevice(NULL,D3D_DRIVER_TYPE_WARP,NULL,0,&required,1,D3D11_SDK_VERSION,&device,&level,&context));
    size_t ps_size,vs_size;void *ps=load(L"assets/generated/overhead/seal.dxbc",&ps_size),*vs=load(L"build/shader_fixture_vs.dxbc",&vs_size);
    ID3D11PixelShader *pixel;ID3D11VertexShader *vertex;
    CHECK(ID3D11Device_CreatePixelShader(device,ps,ps_size,NULL,&pixel));CHECK(ID3D11Device_CreateVertexShader(device,vs,vs_size,NULL,&vertex));free(ps);free(vs);
    ID3D11Texture2D *targets[3],*readback;ID3D11RenderTargetView *views[3];
    D3D11_TEXTURE2D_DESC texture={.Width=32,.Height=32,.MipLevels=1,.ArraySize=1,.Format=DXGI_FORMAT_R32G32B32A32_FLOAT,
        .SampleDesc={1,0},.Usage=D3D11_USAGE_DEFAULT,.BindFlags=D3D11_BIND_RENDER_TARGET};
    for (unsigned i=0;i<3;++i) {CHECK(ID3D11Device_CreateTexture2D(device,&texture,NULL,&targets[i]));CHECK(ID3D11Device_CreateRenderTargetView(device,(ID3D11Resource *)targets[i],NULL,&views[i]));}
    texture.Usage=D3D11_USAGE_STAGING;texture.BindFlags=0;texture.CPUAccessFlags=D3D11_CPU_ACCESS_READ;
    CHECK(ID3D11Device_CreateTexture2D(device,&texture,NULL,&readback));
    ID3D11Buffer *parameters,*instance;D3D11_BUFFER_DESC buffer={.ByteWidth=16,.Usage=D3D11_USAGE_DEFAULT,.BindFlags=D3D11_BIND_CONSTANT_BUFFER};
    CHECK(ID3D11Device_CreateBuffer(device,&buffer,NULL,&parameters));buffer.ByteWidth=640;CHECK(ID3D11Device_CreateBuffer(device,&buffer,NULL,&instance));
    float values[160]={0};values[23*4]=1;ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)instance,0,NULL,values,0,0);
    ID3D11RasterizerState *raster;D3D11_RASTERIZER_DESC raster_desc={.FillMode=D3D11_FILL_SOLID,.CullMode=D3D11_CULL_NONE,.DepthClipEnable=TRUE};
    CHECK(ID3D11Device_CreateRasterizerState(device,&raster_desc,&raster));ID3D11DeviceContext_RSSetState(context,raster);
    D3D11_VIEWPORT viewport={.Width=32,.Height=32,.MinDepth=0,.MaxDepth=1};ID3D11DeviceContext_RSSetViewports(context,1,&viewport);
    ID3D11DeviceContext_IASetPrimitiveTopology(context,D3D11_PRIMITIVE_TOPOLOGY_TRIANGLELIST);
    ID3D11DeviceContext_VSSetShader(context,vertex,NULL,0);ID3D11DeviceContext_PSSetShader(context,pixel,NULL,0);
    ID3D11DeviceContext_VSSetConstantBuffers(context,0,1,&parameters);ID3D11DeviceContext_PSSetConstantBuffers(context,8,1,&instance);
    ID3D11DeviceContext_OMSetRenderTargets(context,3,views,NULL);
    unsigned cases=0;
    for (unsigned base=5;base<=105;base+=10) for (unsigned step=0;step<=10;++step) for (unsigned translation=0;translation<2;++translation) {
        const float alpha=step*.1f;
        const float transform[4]={base+.02f+.96f*alpha,translation ? 10000.f : 0,translation ? -5000.f : 0,800};
        ID3D11DeviceContext_UpdateSubresource(context,(ID3D11Resource *)parameters,0,NULL,transform,0,0);
        const float clear[4]={0};for (unsigned i=0;i<3;++i) ID3D11DeviceContext_ClearRenderTargetView(context,views[i],clear);
        ID3D11DeviceContext_Draw(context,3,0);ID3D11DeviceContext_CopyResource(context,(ID3D11Resource *)readback,(ID3D11Resource *)targets[0]);
        D3D11_MAPPED_SUBRESOURCE mapped;CHECK(ID3D11DeviceContext_Map(context,(ID3D11Resource *)readback,0,D3D11_MAP_READ,0,&mapped));
        const float *sample=(const float *)((const uint8_t *)mapped.pData+16*mapped.RowPitch)+16*4;
        const float actual=sample[3];
        if (!isfinite(actual) || fabsf(actual-alpha*.5f)>.015f) {fprintf(stderr,"Opacity scale %.6f translation %u expected %.4f actual %.4f\n",transform[0],translation,alpha*.5f,actual);exit(1);}
        ID3D11DeviceContext_Unmap(context,(ID3D11Resource *)readback,0);++cases;
    }
    ID3D11DeviceContext_ClearState(context);ID3D11RasterizerState_Release(raster);
    ID3D11Buffer_Release(instance);ID3D11Buffer_Release(parameters);ID3D11Texture2D_Release(readback);
    for (unsigned i=0;i<3;++i) {ID3D11RenderTargetView_Release(views[i]);ID3D11Texture2D_Release(targets[i]);}
    ID3D11PixelShader_Release(pixel);ID3D11VertexShader_Release(vertex);ID3D11DeviceContext_Release(context);ID3D11Device_Release(device);
    printf("PASS: %u offscreen production DXBC opacity cases on D3D11 WARP, scale 5-105, alpha 0-1, translated coordinates; no game/render-order acceptance\n",cases);
    return 0;
}
