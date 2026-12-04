#include "RoundedBox.hpp"

using namespace cocos2d;

namespace lazer {

namespace {
    constexpr auto PROGRAM_KEY = "lazer.rounded-box";

    // cocos prepends CC_MVPMatrix etc. and precision defines for desktop GL.
    constexpr auto VERT = R"(
attribute vec4 a_position;
varying vec2 v_pos;
void main() {
    gl_Position = CC_MVPMatrix * a_position;
    v_pos = a_position.xy;
}
)";

    constexpr auto FRAG = R"(
#ifdef GL_ES
precision highp float;
#endif
varying vec2 v_pos;
uniform vec2 u_size;
uniform vec4 u_radius; // top-right, bottom-right, top-left, bottom-left
uniform float u_pxPerUnit;
uniform vec4 u_fill;
uniform float u_border;
uniform vec4 u_borderColor;
uniform float u_shadow;
uniform vec4 u_shadowColor;
uniform float u_useTex;
uniform vec4 u_uv;      // xy = uv of the box's top-left, zw = uv size covered by the box
uniform float u_shift;  // texture shift, in box widths
uniform vec4 u_fill2;
uniform vec3 u_grad;    // x = on, y = angle (radians), z = phase
uniform sampler2D CC_Texture0;

float sdRoundBox(vec2 p, vec2 halfSize, vec4 radii) {
    vec2 side = p.x > 0.0 ? radii.xy : radii.zw;
    float r = p.y > 0.0 ? side.x : side.y;
    vec2 q = abs(p) - halfSize + r;
    return length(max(q, 0.0)) + min(max(q.x, q.y), 0.0) - r;
}

void main() {
    vec2 halfSize = u_size * 0.5;
    float d = sdRoundBox(v_pos - halfSize, halfSize, u_radius);

    // 1px-wide anti-aliasing band, in screen pixels.
    float fill = clamp(0.5 - d * u_pxPerUnit, 0.0, 1.0);
    float inner = clamp(0.5 - (d + u_border) * u_pxPerUnit, 0.0, 1.0);

    vec4 fillColor = u_fill;
    if (u_grad.x > 1.5) {
        fillColor = mix(u_fill2, u_fill, clamp(v_pos.y / u_size.y, 0.0, 1.0));
    } else if (u_grad.x > 0.5) {
        // Two soft waves drifting across each other: a gradient that never sits still.
        vec2 local = v_pos / u_size - 0.5;
        vec2 dir = vec2(cos(u_grad.y), sin(u_grad.y));
        vec2 perp = vec2(-dir.y, dir.x);
        float f = 0.5 + 0.5 * sin(dot(local, dir) * 4.2 + u_grad.z);
        f = mix(f, 0.5 + 0.5 * sin(dot(local, perp) * 3.1 - u_grad.z * 0.7), 0.3);
        fillColor = mix(u_fill, u_fill2, smoothstep(0.0, 1.0, f));
    }
    if (u_useTex > 0.5) {
        vec2 local = v_pos / u_size;
        local.x -= u_shift;
        float inside = step(0.0, local.x) * step(local.x, 1.0);
        vec4 t = texture2D(CC_Texture0, u_uv.xy + vec2(local.x, 1.0 - local.y) * u_uv.zw);
        fillColor = vec4(t.rgb * u_fill.rgb, t.a * u_fill.a * inside);
    }

    // Premultiplied colours.
    vec4 body = mix(u_borderColor, fillColor, u_border > 0.0 ? inner : 1.0);
    body.rgb *= body.a;
    body *= fill;

    vec4 shadow = vec4(0.0);
    if (u_shadow > 0.0) {
        float s = 1.0 - smoothstep(0.0, u_shadow, max(d, 0.0));
        shadow = vec4(u_shadowColor.rgb * u_shadowColor.a, u_shadowColor.a) * s * s * (1.0 - fill);
    }

    gl_FragColor = body + shadow;
}
)";

    struct Uniforms {
        GLuint program = 0;
        GLint size, radius, pxPerUnit, fill, border, borderColor, shadow, shadowColor, useTex, uv, shift, fill2, grad;
    } g_uniforms;

    // Looked up lazily so a re-linked program (e.g. after a GL context reset) is picked up.
    void fetchUniforms(GLuint id) {
        if (g_uniforms.program == id) return;
        g_uniforms = {
            id,
            glGetUniformLocation(id, "u_size"),
            glGetUniformLocation(id, "u_radius"),
            glGetUniformLocation(id, "u_pxPerUnit"),
            glGetUniformLocation(id, "u_fill"),
            glGetUniformLocation(id, "u_border"),
            glGetUniformLocation(id, "u_borderColor"),
            glGetUniformLocation(id, "u_shadow"),
            glGetUniformLocation(id, "u_shadowColor"),
            glGetUniformLocation(id, "u_useTex"),
            glGetUniformLocation(id, "u_uv"),
            glGetUniformLocation(id, "u_shift"),
            glGetUniformLocation(id, "u_fill2"),
            glGetUniformLocation(id, "u_grad"),
        };
    }

    void uniformColor(GLint loc, ccColor4B c, float alphaMul, ccColor3B tint) {
        glUniform4f(loc,
            c.r / 255.f * tint.r / 255.f,
            c.g / 255.f * tint.g / 255.f,
            c.b / 255.f * tint.b / 255.f,
            c.a / 255.f * alphaMul);
    }
}

CCGLProgram* RoundedBox::program() {
    auto cache = CCShaderCache::sharedShaderCache();
    if (auto p = cache->programForKey(PROGRAM_KEY)) return p;

    auto p = new CCGLProgram();
    p->initWithVertexShaderByteArray(VERT, FRAG);
    p->addAttribute(kCCAttributeNamePosition, kCCVertexAttrib_Position);
    p->link();
    p->updateUniforms();

    cache->addProgram(p, PROGRAM_KEY);
    p->release();
    return p;
}

RoundedBox* RoundedBox::create(CCSize size, float radius, ccColor4B color) {
    auto ret = new RoundedBox();
    if (ret->init(size, radius, color)) {
        ret->autorelease();
        return ret;
    }
    delete ret;
    return nullptr;
}

bool RoundedBox::init(CCSize size, float radius, ccColor4B color) {
    if (!CCNodeRGBA::init()) return false;
    this->setContentSize(size);
    this->setAnchorPoint({0.5f, 0.5f});
    this->setCascadeOpacityEnabled(true);
    this->setCascadeColorEnabled(true);
    m_radius = radius;
    m_fill = color;
    this->setShaderProgram(program());
    return true;
}

void RoundedBox::setTexture(CCTexture2D* texture) {
    if (texture) texture->retain();
    CC_SAFE_RELEASE(m_texture);
    m_texture = texture;
}

void RoundedBox::draw() {
    auto size = this->getContentSize();
    if (size.width <= 0 || size.height <= 0) return;

    // Screen pixels per node unit, so the AA band stays 1px wide at any scale.
    auto t = this->nodeToWorldTransform();
    float worldScale = std::sqrt(t.a * t.a + t.b * t.b);
    float pxPerUnit = worldScale * CCEGLView::sharedOpenGLView()->getScaleX();

    float pad = m_shadowSize + 1.f;
    GLfloat verts[] = {
        -pad, -pad,
        size.width + pad, -pad,
        -pad, size.height + pad,
        size.width + pad, size.height + pad,
    };

    CC_NODE_DRAW_SETUP();
    fetchUniforms(this->getShaderProgram()->getProgram());
    // Premultiplied output: additive keeps adding the colour, never darkens.
    ccGLBlendFunc(GL_ONE, m_additive ? GL_ONE : GL_ONE_MINUS_SRC_ALPHA);

    float alpha = this->getDisplayedOpacity() / 255.f;
    auto tint = this->getDisplayedColor();
    float maxRadius = std::min(size.width, size.height) * 0.5f;
    auto corner = [&](float r) { return std::min(r < 0 ? m_radius : r, maxRadius); };

    glUniform2f(g_uniforms.size, size.width, size.height);
    glUniform4f(g_uniforms.radius, corner(m_corners.tr), corner(m_corners.br), corner(m_corners.tl), corner(m_corners.bl));
    glUniform1f(g_uniforms.pxPerUnit, pxPerUnit);
    uniformColor(g_uniforms.fill, m_fill, alpha, tint);
    glUniform1f(g_uniforms.border, m_borderWidth);
    uniformColor(g_uniforms.borderColor, m_borderColor, alpha, tint);
    glUniform1f(g_uniforms.shadow, m_shadowSize);
    uniformColor(g_uniforms.shadowColor, m_shadowColor, alpha, {255, 255, 255});

    glUniform3f(g_uniforms.grad, m_gradient ? (m_linear ? 2.f : 1.f) : 0.f, m_gradientAngle, m_gradientPhase);
    if (m_gradient) uniformColor(g_uniforms.fill2, m_fill2, alpha, tint);

    glUniform1f(g_uniforms.useTex, m_texture ? 1.f : 0.f);
    if (m_texture) {
        // FillMode.Fill: crop the texture to the box's aspect ratio, centred.
        auto tex = m_texture->getContentSizeInPixels();
        float boxAspect = size.width / size.height;
        float texAspect = tex.height > 0 ? tex.width / tex.height : 1.f;
        float uw = 1.f, uh = 1.f;
        if (texAspect > boxAspect) uw = boxAspect / texAspect;
        else uh = texAspect / boxAspect;
        // NPOT textures may be padded: only [0, maxS] x [0, maxT] holds the image.
        float maxS = m_texture->getMaxS(), maxT = m_texture->getMaxT();
        glUniform4f(g_uniforms.uv, (1 - uw) / 2 * maxS, (1 - uh) / 2 * maxT, uw * maxS, uh * maxT);
        glUniform1f(g_uniforms.shift, m_textureShift);
        ccGLBindTexture2D(m_texture->getName());
    }

    ccGLEnableVertexAttribs(kCCVertexAttribFlag_Position);
    glVertexAttribPointer(kCCVertexAttrib_Position, 2, GL_FLOAT, GL_FALSE, 0, verts);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);

#ifndef GEODE_IS_MACOS
    // macOS GD does not export cocos2d's diagnostic draw counter.
    CC_INCREMENT_GL_DRAWS(1);
#endif
}

} // namespace lazer
