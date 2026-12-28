#include "headset.hpp"
namespace vr {
void Headset::actions(bool touchPlus) {
    handPaths[0]=path("/user/hand/left");handPaths[1]=path("/user/hand/right");
    XrActionSetCreateInfo set{XR_TYPE_ACTION_SET_CREATE_INFO};
    std::strcpy(set.actionSetName,"tools");
    std::strcpy(set.localizedActionSetName,"Tiny and Big VR");
    check(xrCreateActionSet(instance,&set,&actionSet),"xrCreateActionSet");
    auto make=[&](XrAction& out,XrActionType type,const char* name,const char* display) {
        XrActionCreateInfo info{XR_TYPE_ACTION_CREATE_INFO};
        std::strcpy(info.actionName,name);std::strcpy(info.localizedActionName,display);
        info.actionType=type;
        info.countSubactionPaths=2;info.subactionPaths=handPaths;
        check(xrCreateAction(actionSet,&info,&out),name);
    };
    make(aim,XR_ACTION_TYPE_POSE_INPUT,"point","Apontar");
    make(grip,XR_ACTION_TYPE_POSE_INPUT,"hold","Segurar");
    make(trigger,XR_ACTION_TYPE_FLOAT_INPUT,"trigger","Laser ou corda");
    make(squeeze,XR_ACTION_TYPE_FLOAT_INPUT,"squeeze","Modo foguete");
    make(stick,XR_ACTION_TYPE_VECTOR2F_INPUT,"stick","Movimento e giro");
    make(primary,XR_ACTION_TYPE_BOOLEAN_INPUT,"primary","Pular ou recentralizar");
    make(secondary,XR_ACTION_TYPE_BOOLEAN_INPUT,"secondary","Foguete ou voltar");
    make(stickClick,XR_ACTION_TYPE_BOOLEAN_INPUT,"stickclick","Pressionar analogico");
    make(vibration,XR_ACTION_TYPE_VIBRATION_OUTPUT,"vibrate","Vibracao");
    auto suggest=[&](const char* profile, bool simple){
        std::vector<XrActionSuggestedBinding> items;
        for(int h=0;h<2;h++){
            std::string prefix=h?"/user/hand/right/":"/user/hand/left/";
            auto map=[&](XrAction action,const char* control){
                items.push_back({action,path((prefix+control).c_str())});
            };
            map(aim,"input/aim/pose");map(grip,"input/grip/pose");
            map(vibration,"output/haptic");
            if(!simple) {
                map(trigger,"input/trigger/value");map(squeeze,"input/squeeze/value");
                map(stick,"input/thumbstick");map(stickClick,"input/thumbstick/click");
                map(primary,h?"input/a/click":"input/x/click");
                map(secondary,h?"input/b/click":"input/y/click");
            } else map(trigger,"input/select/click");
        }
        XrInteractionProfileSuggestedBinding b{XR_TYPE_INTERACTION_PROFILE_SUGGESTED_BINDING};
        b.interactionProfile=path(profile);
        b.countSuggestedBindings=uint32_t(items.size());
        b.suggestedBindings=items.data();
        XrResult result=xrSuggestInteractionProfileBindings(instance,&b);
        note("Bindings %s %d",profile,int(result));
        return XR_SUCCEEDED(result);
    };
    // Keep the standard profiles for runtimes that emulate Touch or lack
    // the optional Quest 3 extension. Both Touch profiles share these paths.
    bool plus=touchPlus && suggest("/interaction_profiles/meta/touch_controller_plus",false);
    bool touch=suggest("/interaction_profiles/oculus/touch_controller",false);
    bool simple=suggest("/interaction_profiles/khr/simple_controller",true);
    if(!plus && !touch && !simple)throw std::runtime_error("Nenhum perfil de controle aceito");
    for(int i=0;i<2;i++) {
        XrActionSpaceCreateInfo ai{XR_TYPE_ACTION_SPACE_CREATE_INFO};
        ai.poseInActionSpace=identity;ai.subactionPath=handPaths[i];
        ai.action=aim;
        check(xrCreateActionSpace(session,&ai,&aimSpace[i]),"create aim pose");
        ai.action=grip;
        check(xrCreateActionSpace(session,&ai,&gripSpace[i]),"create grip pose");
    }
    XrSessionActionSetsAttachInfo info{XR_TYPE_SESSION_ACTION_SETS_ATTACH_INFO};
    info.actionSets=&actionSet;info.countActionSets=1;
    check(xrAttachSessionActionSets(session,&info),"xrAttachSessionActionSets");
}

void Headset::reportProfiles() {
    // Accepted binding suggestions alone do not identify the runtime's
    // chosen profile. Pose and action state still determine availability.
    for(int i=0;i<2;i++) {
        XrInteractionProfileState profile{XR_TYPE_INTERACTION_PROFILE_STATE};
        auto result=xrGetCurrentInteractionProfile(session,handPaths[i],&profile);
        char name[XR_MAX_PATH_LENGTH]="none";
        uint32_t count=0;
        if(XR_SUCCEEDED(result) && profile.interactionProfile!=XR_NULL_PATH)
            result=xrPathToString(instance,profile.interactionProfile,sizeof name,&count,name);
        if(XR_SUCCEEDED(result))note("Active profile %s %s",i?"right":"left",name);
        else note("Could not query profile for hand %d (%d)",i,int(result));
    }
}

void Headset::locateHands(Tracking& t) {
    XrActiveActionSet set{actionSet,XR_NULL_PATH};
    XrActionsSyncInfo si{XR_TYPE_ACTIONS_SYNC_INFO};
    si.countActiveActionSets=1;si.activeActionSets=&set;
    XrResult result=xrSyncActions(session,&si);
    if(result==XR_SESSION_NOT_FOCUSED){t.focused=false;return;}
    check(result,"xrSyncActions");
    for(int i=0;i<2;i++){
        auto& h=t.hands[i];
        XrActionStateGetInfo get{XR_TYPE_ACTION_STATE_GET_INFO};
        get.subactionPath=handPaths[i];
        auto locate=[&](XrAction a,XrSpace s,Pose& out){
            get.action=a;
            XrActionStatePose st{XR_TYPE_ACTION_STATE_POSE};
            check(xrGetActionStatePose(session,&get,&st),"xrGetActionStatePose");
            if(!st.isActive)return false;
            XrSpaceLocation sl{XR_TYPE_SPACE_LOCATION};
            check(xrLocateSpace(s,space,frame.predictedDisplayTime,&sl),"xrLocateSpace");
            constexpr auto need=XR_SPACE_LOCATION_ORIENTATION_VALID_BIT | XR_SPACE_LOCATION_POSITION_VALID_BIT |
                                XR_SPACE_LOCATION_POSITION_TRACKED_BIT | XR_SPACE_LOCATION_ORIENTATION_TRACKED_BIT;
            if((sl.locationFlags&need)!=need)return false;
            out=pose(sl.pose);return out.valid();
        };
        auto button=[&](XrAction a){
            get.action=a;
            XrActionStateBoolean st{XR_TYPE_ACTION_STATE_BOOLEAN};
            check(xrGetActionStateBoolean(session,&get,&st),"xrGetActionStateBoolean");
            return st.isActive && st.currentState;
        };
        auto value=[&](XrAction a){
            get.action=a;
            XrActionStateFloat st{XR_TYPE_ACTION_STATE_FLOAT};
            check(xrGetActionStateFloat(session,&get,&st),"xrGetActionStateFloat");
            return st.isActive ? st.currentState : 0.f;
        };
        h.tracked=locate(aim,aimSpace[i],h.aim);
        if(!locate(grip,gripSpace[i],h.grip)) h.grip=h.aim;
        h.primary=button(primary);h.secondary=button(secondary);h.stickClick=button(stickClick);
        if(h.tracked) {h.trigger=value(trigger);h.squeeze=value(squeeze);}
        get.action=stick;
        XrActionStateVector2f st{XR_TYPE_ACTION_STATE_VECTOR2F};
        check(xrGetActionStateVector2f(session,&get,&st),"xrGetActionStateVector2f");
        if(st.isActive){h.stickX=st.currentState.x;h.stickY=st.currentState.y;}
    }
}
void Headset::vibrate(int i,float amount,float seconds) {
    if(!session || state!=XR_SESSION_STATE_FOCUSED || i<0 || i>1 || !vibration)return;
    XrHapticVibration h{XR_TYPE_HAPTIC_VIBRATION};
    h.amplitude=std::clamp(amount,0.f,1.f);
    h.frequency=XR_FREQUENCY_UNSPECIFIED;
    h.duration=std::max<XrDuration>(1000000,XrDuration(seconds*1.e9));
    XrHapticActionInfo info{XR_TYPE_HAPTIC_ACTION_INFO};
    info.action=vibration;info.subactionPath=handPaths[i];
    XrResult result=xrApplyHapticFeedback(session,&info,reinterpret_cast<XrHapticBaseHeader*>(&h));
    if(result!=XR_SUCCESS)note("Haptic request failed hand=%d result=%d",i,int(result));
}
}
