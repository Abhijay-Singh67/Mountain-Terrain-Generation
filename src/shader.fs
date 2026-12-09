#version 330 core

in vec3 fragPos;
in vec3 Normal;

uniform vec3 viewPos;
uniform float intensity;
uniform float minHeight;
uniform float maxHeight;

out vec4 fragColor;

void main() {
    vec3 norm = normalize(Normal);
    vec3 viewDir = normalize(viewPos - fragPos);

    // Lower sun angle rakes across carved gullies and ridges for stronger relief
    vec3 lightDir = normalize(vec3(0.75f, 0.38f, 0.45f));

    // Stretch elevation factor slightly inward since fBm rarely hits +/- 1.0 extremes
    float span = max(maxHeight - minHeight, 0.0001f);
    float hNorm = clamp((fragPos.y - minHeight) / span, 0.0f, 1.0f);
    float heightFactor = smoothstep(0.15f, 0.85f, hNorm);

    // Slope factor: 0.0 on gentle/flat hills, 1.0 only on steep faces & carved gully walls
    float steepness = 1.0f - clamp(norm.y, 0.0f, 1.0f);
    float rockMask = smoothstep(0.22f, 0.52f, steepness);

    // Biome palette: valley grass -> highland meadow -> exposed gully rock -> peak scree
    vec3 valleyGrass   = vec3(0.30f, 0.50f, 0.24f);
    vec3 highlandGrass = vec3(0.46f, 0.56f, 0.34f);
    vec3 gullyRock     = vec3(0.52f, 0.49f, 0.45f);
    vec3 peakStone     = vec3(0.84f, 0.81f, 0.76f);

    vec3 turfColor = mix(valleyGrass, highlandGrass, heightFactor);
    vec3 rockColor = mix(gullyRock, peakStone, smoothstep(0.55f, 0.95f, hNorm));
    vec3 baseColor = mix(turfColor, rockColor, rockMask);

    // Hemisphere + directional lighting (keeps shadow side bright & cool-tinted, never murky)
    float diff = max(dot(norm, lightDir), 0.0f);
    vec3 shadowTint = vec3(0.58f, 0.63f, 0.72f); // subtle cool sky fill in shadowed gullies
    vec3 sunTint    = vec3(1.25f, 1.22f, 1.15f); // warm direct light on facing ridge walls
    vec3 lighting   = mix(shadowTint, sunTint, diff);

    // Subtle matte specular on exposed rock faces only
    vec3 halfDir = normalize(lightDir + viewDir);
    float spec = pow(max(dot(norm, halfDir), 0.0f), 24.0f) * rockMask * 0.08f;

    vec3 finalColor = (baseColor * lighting + vec3(spec)) * intensity;
    fragColor = vec4(finalColor, 1.0f);
}