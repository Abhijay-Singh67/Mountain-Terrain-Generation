#version 330 core

in vec3 fragPos;
in vec3 Normal;

uniform vec3 viewPos;
uniform float intensity;
uniform float minHeight;
uniform float maxHeight;

out vec4 fragColor;

void main() {
    // 1. Compute per-triangle flat normal from screen-space position derivatives
    vec3 geomNormal = normalize(cross(dFdx(fragPos), dFdy(fragPos)));
    // Ensure normal faces upward regardless of winding order
    if (geomNormal.y < 0.0f) {
        geomNormal = -geomNormal;
    }

    // 2. Normalized height [0, 1]
    float span = max(maxHeight - minHeight, 0.0001f);
    float hNorm = clamp((fragPos.y - minHeight) / span, 0.0f, 1.0f);

    // 3. Elevation band thresholds (tune these 3 numbers to taste)
    float waterLevel = 0.08f; // Lowest basin areas become flat blue water
    float grassTop   = 0.24f; // Green shoreline belt
    float snowStart  = 0.68f; // White snow caps

    // Crisp, stylized low-poly palette matching the reference image
    vec3 waterColor = vec3(0.18f, 0.56f, 0.90f);
    vec3 grassColor = vec3(0.22f, 0.55f, 0.16f);
    vec3 rockColor  = vec3(0.36f, 0.23f, 0.17f);
    vec3 snowColor  = vec3(0.92f, 0.93f, 0.95f);

    // Tight transition bands (use 0.001f for razor-sharp step edges, 0.02f for slight anti-aliasing)
    float edge = 0.015f;
    vec3 baseColor = grassColor;
    baseColor = mix(baseColor, rockColor, smoothstep(grassTop - edge, grassTop + edge, hNorm));
    baseColor = mix(baseColor, snowColor, smoothstep(snowStart - edge, snowStart + edge, hNorm));

    bool isWater = (hNorm <= waterLevel);
    if (isWater) {
        baseColor  = waterColor;
        geomNormal = vec3(0.0f, 1.0f, 0.0f); // Smooth flat water surface
    }

    // 4. Directional facet lighting
    vec3 lightDir = normalize(vec3(0.65f, 0.55f, 0.50f));
    float diff = max(dot(geomNormal, lightDir), 0.0f);

    // Distinct light vs. shadow side so every triangle facet reads clearly
    vec3 ambient  = vec3(0.38f, 0.40f, 0.44f);
    vec3 sunLight = vec3(0.85f, 0.83f, 0.78f);
    vec3 lighting = isWater ? vec3(0.95f, 0.98f, 1.0f) : (ambient + sunLight * diff);

    fragColor = vec4(baseColor * lighting * intensity, 1.0f);
}