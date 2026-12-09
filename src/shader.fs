#version 330 core

in vec3 fragPos;
in vec3 Normal;

uniform vec3 viewPos;
uniform float intensity;
out vec4 fragColor;

void main() {
    vec3 lightDir = normalize(vec3(0.4f, 1.0f, 0.3f));
    vec3 viewDir = normalize(viewPos - fragPos);
    float heightFactor = clamp((fragPos.y + 25.0) / 60.0, 0.0, 1.0);
    vec3 baseColor = mix(vec3(0.25, 0.45, 0.20), vec3(0.85, 0.80, 0.75), heightFactor);
    vec3 norm = normalize(Normal);

    float diff = max(dot(norm, lightDir), 0.0f);

    vec3 reflectedRay = reflect(-lightDir, norm);
    float spec = pow(max(dot(viewDir, reflectedRay), 0.0f), 32.0f);

    float lightFactor = mix(0.80f, 1.20f, diff) + 0.10f * spec;

    fragColor = vec4(baseColor * lightFactor * intensity, 1.0f);
}