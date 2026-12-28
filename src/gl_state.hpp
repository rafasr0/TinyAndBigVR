#pragma once
#include "common.hpp"
#include "visual.hpp"

namespace vr {
struct RenderState {
    PFNGLUSEPROGRAMPROC use=glproc<PFNGLUSEPROGRAMPROC>("glUseProgram");
    PFNGLACTIVETEXTUREPROC texture=glproc<PFNGLACTIVETEXTUREPROC>("glActiveTexture");
    GLint program{},active{},mode{};
    RenderState(float tangent,float farPlane) {
        glGetIntegerv(GL_CURRENT_PROGRAM,&program);
        glGetIntegerv(GL_ACTIVE_TEXTURE,&active);
        glGetIntegerv(GL_MATRIX_MODE,&mode);
        glPushAttrib(GL_ALL_ATTRIB_BITS);
        use(0);
        glDisable(GL_VERTEX_PROGRAM_ARB);glDisable(GL_FRAGMENT_PROGRAM_ARB);
        glDisable(GL_CULL_FACE);glDisable(GL_LIGHTING);glDisable(GL_FOG);
        glDisable(GL_BLEND);glDisable(GL_ALPHA_TEST);glDisable(GL_STENCIL_TEST);
        glDisable(GL_SCISSOR_TEST);glDisable(GL_POLYGON_OFFSET_FILL);
        glDisable(GL_COLOR_LOGIC_OP);glDisable(GL_FRAMEBUFFER_SRGB);
        GLint n=0;glGetIntegerv(GL_MAX_TEXTURE_UNITS,&n);
        for(int i=0;i<n;i++){
            texture(GL_TEXTURE0+i);
            glDisable(GL_TEXTURE_1D);glDisable(GL_TEXTURE_2D);glDisable(GL_TEXTURE_3D);
            glDisable(GL_TEXTURE_CUBE_MAP);glDisable(GL_TEXTURE_RECTANGLE);
        }
        texture(GL_TEXTURE0);
        glMatrixMode(GL_TEXTURE);glPushMatrix();glLoadIdentity();
        glTexEnvi(GL_TEXTURE_ENV,GL_TEXTURE_ENV_MODE,GL_MODULATE);
        glEnable(GL_DEPTH_TEST);glDepthMask(GL_TRUE);glDepthFunc(GL_LEQUAL);
        glDepthRange(0,1);glColorMask(GL_TRUE,GL_TRUE,GL_TRUE,GL_TRUE);
        glPolygonMode(GL_FRONT_AND_BACK,GL_FILL);glShadeModel(GL_FLAT);
        glMatrixMode(GL_PROJECTION);glPushMatrix();glLoadIdentity();
        double bound=nearPlane*tangent;
        glFrustum(-bound,bound,-bound,bound,nearPlane,farPlane);
        glMatrixMode(GL_MODELVIEW);glPushMatrix();glLoadIdentity();
    }
    ~RenderState() {
        glMatrixMode(GL_MODELVIEW);glPopMatrix();
        glMatrixMode(GL_PROJECTION);glPopMatrix();
        texture(GL_TEXTURE0);glMatrixMode(GL_TEXTURE);glPopMatrix();
        glMatrixMode(mode);glPopAttrib();use(program);texture(active);
    }
};
}
