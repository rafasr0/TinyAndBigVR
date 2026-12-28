#include <openxr/openxr.h>
#include <cstdio>
#include <cstring>
#include <vector>
int main() {
    uint32_t n=0;
    XrResult result=xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr);
    if(XR_FAILED(result)) {
        std::printf("OpenXR indisponivel (%d). Conecte o Quest ao PC no Virtual Desktop e confira o runtime OpenXR no Streamer.\n",int(result));
        return 2;
    }
    std::vector<XrExtensionProperties> exts(n,{XR_TYPE_EXTENSION_PROPERTIES});
    bool direct=false;
    if (XR_FAILED(xrEnumerateInstanceExtensionProperties(nullptr,n,&n,exts.data()))) return 2;
    for(auto& e:exts) if(!std::strcmp(e.extensionName,"XR_KHR_D3D11_enable")) direct=true;
    XrInstanceCreateInfo ci{XR_TYPE_INSTANCE_CREATE_INFO};
    std::strcpy(ci.applicationInfo.applicationName,"TinyAndBigVR");
    ci.applicationInfo.apiVersion=XR_MAKE_VERSION(1,0,0);
    XrInstance i=XR_NULL_HANDLE;
    result=xrCreateInstance(&ci,&i);
    if(XR_FAILED(result)) {std::printf("Falha ao iniciar OpenXR (%d).\n",int(result));return 3;}
    XrInstanceProperties p{XR_TYPE_INSTANCE_PROPERTIES};
    xrGetInstanceProperties(i,&p);
    std::printf("Runtime OpenXR: %s | Direct3D 11: %s\n",p.runtimeName,direct?"sim":"nao");
    XrSystemGetInfo sys{XR_TYPE_SYSTEM_GET_INFO};
    sys.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId id=XR_NULL_SYSTEM_ID;
    result=xrGetSystem(i,&sys,&id);
    if(XR_SUCCEEDED(result)) {
        XrSystemProperties info{XR_TYPE_SYSTEM_PROPERTIES};
        xrGetSystemProperties(i,id,&info);
        std::printf("Headset: %s | posicao: %u | orientacao: %u\n",info.systemName,
                    info.trackingProperties.positionTracking,info.trackingProperties.orientationTracking);
    } else std::printf("Sem headset pronto (%d). Conecte o Quest no Virtual Desktop e reabra o mod.\n",int(result));
    xrDestroyInstance(i);
    return XR_FAILED(result)?4:(direct?0:5);
}
