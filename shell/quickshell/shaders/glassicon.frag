#version 440
// Gill(OS) "Clear" and "Tinted" app icons: turns an app's colourful icon into glass. Bright parts
// of the icon become bright, solid glass; dark parts turn see-through, so the shape stays
// recognisable (Brave's lion, VLC's cone) without its colours. A soft sheen runs top to bottom, the
// outline catches a little light, and a specular streak follows the pointer (shine).
layout(location = 0) in vec2 qt_TexCoord0;
layout(location = 0) out vec4 fragColor;
layout(std140, binding = 0) uniform buf {
    mat4 qt_Matrix;
    float qt_Opacity;
    float tinted;  // 0 clear glass, 1 washed with the accent colour
    float light;   // 1 in light mode: dark glass that reads on bright wallpapers
    float shine;   // -1 .. 1: where the specular streak sits (moves with the pointer)
    float px;      // one texel, for the outline
    vec4 tint;     // the accent colour
};
layout(binding = 1) uniform sampler2D source;

float lumAt(vec2 uv) {
    vec4 s = texture(source, uv);
    vec3 c = s.a > 0.001 ? s.rgb / s.a : vec3(0.0);
    return dot(c, vec3(0.299, 0.587, 0.114)) * s.a;
}

void main() {
    vec2 uv = qt_TexCoord0;
    vec4 s = texture(source, uv);
    float a = s.a;
    vec3 c = a > 0.001 ? s.rgb / a : vec3(0.0);
    float lum = dot(c, vec3(0.299, 0.587, 0.114));
    // glass body: dark areas see-through, bright areas solid (a contrast curve keeps details apart)
    float body = a * (0.07 + 0.93 * smoothstep(0.20, 0.92, lum));
    // outline and inner details: where brightness changes, the glass edge catches light
    float d = px * 1.5;
    float l0 = lum * a;
    float edge = abs(lumAt(uv + vec2(d, 0.0)) - l0) + abs(lumAt(uv - vec2(d, 0.0)) - l0)
               + abs(lumAt(uv + vec2(0.0, d)) - l0) + abs(lumAt(uv - vec2(0.0, d)) - l0);
    float rim = abs(texture(source, uv + vec2(d, 0.0)).a - a) + abs(texture(source, uv - vec2(0.0, d)).a - a);
    // a dark backdrop's outer edge stays faint (an icon drawn on a black square shouldn't show the square)
    edge = clamp(edge * 0.9 + rim * 0.8 * (0.15 + 0.85 * lum), 0.0, 1.0);
    // sheen: brighter at the top, like light from above
    float sheen = mix(1.06, 0.80, uv.y);
    // specular streak, diagonal, moving with the pointer
    float t = (uv.x + uv.y * 0.55) - (0.42 + shine * 0.45);
    float spec = exp(-t * t / 0.012) * 0.45;
    vec3 base;
    if (tinted > 0.5) {
        base = mix(tint.rgb * 1.15, vec3(1.0), 0.30 + 0.55 * lum);
    } else if (light > 0.5) {
        base = mix(vec3(0.10, 0.11, 0.14), vec3(0.30, 0.31, 0.36), lum); // dark glass on bright wallpapers
    } else {
        base = vec3(1.0);
    }
    float alpha = clamp(body * 0.90 + edge * 0.55, 0.0, 1.0) * step(0.004, a + edge);
    vec3 col = base * sheen + vec3(spec) * (light > 0.5 && tinted < 0.5 ? 0.35 : 1.0) + vec3(edge * 0.25);
    fragColor = vec4(clamp(col, 0.0, 1.0) * alpha, alpha) * qt_Opacity;
}
