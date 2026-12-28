#include <openxr/openxr.h>
#include <cstdio>
#include <cstring>
#include <vector>
int main() {
    uint32_t n=0;
    XrResult result=xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr);
    if(XR_FAILED(result)) {
        if(result == XR_ERROR_RUNTIME_UNAVAILABLE) {
            std::puts("Nenhum runtime OpenXR disponivel no Windows (-51).");
            std::puts("Conecte o Quest pelo Virtual Desktop e confira o runtime OpenXR no Streamer.");
            std::puts("Se voce usa SteamVR, abra-o antes de repetir a verificacao.");
        } else std::printf("Falha ao consultar o OpenXR (%d).\n",int(result));
        return 2;
    }
    std::vector<XrExtensionProperties> exts(n,{XR_TYPE_EXTENSION_PROPERTIES});
    bool direct=false;
    result=xrEnumerateInstanceExtensionProperties(nullptr,n,&n,exts.data());
    if(XR_FAILED(result)) {
        std::printf("Falha ao consultar extensoes OpenXR (%d).\n",int(result));
        return 2;
    }
    for(auto& e:exts) if(!std::strcmp(e.extensionName,"XR_KHR_D3D11_enable")) direct=true;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strcpy(ci.applicationInfo.applicationName,"TinyAndBigVR");
    ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
    const char* graphics="XR_KHR_D3D11_enable";
    if(direct) {ci.enabledExtensionCount=1;ci.enabledExtensionNames=&graphics;}
    XrInstance i=XR_NULL_HANDLE;
    result=xrCreateInstance(&ci,&i);
    if(XR_FAILED(result)) {std::printf("Falha ao iniciar OpenXR (%d).\n",int(result));return 3;}
    XrInstanceProperties p{XR_TYPE_INSTANCE_PROPERTIES};
    result=xrGetInstanceProperties(i,&p);
    if(XR_FAILED(result)) {
        std::printf("Falha ao identificar o runtime (%d).\n",int(result));
        xrDestroyInstance(i);
        return 3;
    }
    std::printf("Runtime OpenXR: %s | Direct3D 11: %s\n",p.runtimeName,direct?"sim":"nao");
    XrSystemGetInfo sys{XR_TYPE_SYSTEM_GET_INFO};
    sys.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId id=XR_NULL_SYSTEM_ID;
    result=xrGetSystem(i,&sys,&id);
    XrSystemProperties info{XR_TYPE_SYSTEM_PROPERTIES};
    if(XR_SUCCEEDED(result)) result=xrGetSystemProperties(i,id,&info);
    xrDestroyInstance(i);
    if(XR_FAILED(result)) {
        std::printf("Sem headset pronto (%d). Conecte o Quest no Virtual Desktop e reabra o mod.\n",int(result));
        return 4;
    }
    const auto& tracking=info.trackingProperties;
    std::printf("Headset: %s | posicao: %s | orientacao: %s\n",info.systemName,
                tracking.positionTracking?"sim":"nao",tracking.orientationTracking?"sim":"nao");
    if(!direct) {
        std::puts("O mod requer um runtime com suporte a Direct3D 11.");
        return 5;
    }
    if(!tracking.positionTracking || !tracking.orientationTracking) {
        std::puts("O headset precisa oferecer rastreamento 6DoF.");
        return 6;
    }
    std::puts("OpenXR com suporte a 6DoF detectado.");
    return 0;
}
