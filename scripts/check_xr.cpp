#include <openxr/openxr.h>
#include "language.hpp"
#include <cstdio>
#include <cstring>
#include <vector>
int main() {
    const auto tr=vr::Language::current();
    const auto yes=tr("yes","sim"),no=tr("no","nao");
    uint32_t n=0;
    XrResult result=xrEnumerateInstanceExtensionProperties(nullptr,0,&n,nullptr);
    if(XR_FAILED(result)) {
        if(result == XR_ERROR_RUNTIME_UNAVAILABLE) {
            std::puts(tr("No OpenXR runtime available on Windows (-51).",
                        "Nenhum runtime OpenXR disponivel no Windows (-51)."));
            std::puts(tr("Connect your Quest via Virtual Desktop and check the OpenXR runtime in the Streamer.",
                        "Conecte o Quest pelo Virtual Desktop e confira o runtime OpenXR no Streamer."));
            std::puts(tr("If you use SteamVR, start it before trying again.",
                        "Se voce usa SteamVR, abra-o antes de repetir a verificacao."));
        } else std::printf(tr("Could not query OpenXR (%d).\n",
                        "Falha ao consultar o OpenXR (%d).\n"),int(result));
        return 2;
    }
    std::vector<XrExtensionProperties> exts(n,{XR_TYPE_EXTENSION_PROPERTIES});
    bool direct=false;
    result=xrEnumerateInstanceExtensionProperties(nullptr,n,&n,exts.data());
    if(XR_FAILED(result)) {
        std::printf(tr("Could not query OpenXR extensions (%d).\n",
                        "Falha ao consultar extensoes OpenXR (%d).\n"),int(result));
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
    if(XR_FAILED(result)) {std::printf(tr("Could not start OpenXR (%d).\n",
                        "Falha ao iniciar OpenXR (%d).\n"),int(result));return 3;}
    XrInstanceProperties p{XR_TYPE_INSTANCE_PROPERTIES};
    result=xrGetInstanceProperties(i,&p);
    if(XR_FAILED(result)) {
        std::printf(tr("Could not identify the runtime (%d).\n",
                        "Falha ao identificar o runtime (%d).\n"),int(result));
        xrDestroyInstance(i);
        return 3;
    }
    std::printf(tr("OpenXR runtime: %s | Direct3D 11: %s\n",
                        "Runtime OpenXR: %s | Direct3D 11: %s\n"),p.runtimeName,direct?yes:no);
    XrSystemGetInfo sys{XR_TYPE_SYSTEM_GET_INFO};
    sys.formFactor=XR_FORM_FACTOR_HEAD_MOUNTED_DISPLAY;
    XrSystemId id=XR_NULL_SYSTEM_ID;
    result=xrGetSystem(i,&sys,&id);
    XrSystemProperties info{XR_TYPE_SYSTEM_PROPERTIES};
    if(XR_SUCCEEDED(result)) result=xrGetSystemProperties(i,id,&info);
    xrDestroyInstance(i);
    if(XR_FAILED(result)) {
        std::printf(tr("Headset not ready (%d). Connect your Quest via Virtual Desktop and restart the mod.\n",
                        "Sem headset pronto (%d). Conecte o Quest no Virtual Desktop e reabra o mod.\n"),int(result));
        return 4;
    }
    const auto& tracking=info.trackingProperties;
    std::printf(tr("Headset: %s | position: %s | orientation: %s\n",
                        "Headset: %s | posicao: %s | orientacao: %s\n"),info.systemName,
                tracking.positionTracking?yes:no,tracking.orientationTracking?yes:no);
    if(!direct) {
        std::puts(tr("The mod requires a runtime that supports Direct3D 11.",
                        "O mod requer um runtime com suporte a Direct3D 11."));
        return 5;
    }
    if(!tracking.positionTracking || !tracking.orientationTracking) {
        std::puts(tr("The headset must support 6DoF tracking.",
                        "O headset precisa oferecer rastreamento 6DoF."));
        return 6;
    }
    std::puts(tr("OpenXR with 6DoF tracking detected.",
                        "OpenXR com suporte a 6DoF detectado."));
    return 0;
}
