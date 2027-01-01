// Stereoscopic 3D from one picture and its depth.
// cfg.x: layout (0 half side by side, 1 half top and bottom, 2 anaglyph, 3 rows, 4 columns, 5 checkerboard).
// cfg.y: the parallax of the far distance, as a share of the picture's width.
// cfg.z: the distance that stands at the screen, in game units.
// cfg.w: 1 swaps the eyes.

// How far right the right eye sees the surface at uv, against the left eye.
float parallax(float2 uv) {
    float z = max(depth(uv), 1.0);
    return cfg.y * clamp(1.0 - cfg.z / z, -1.5, 1.0);
}

// The picture for one eye (-1 left, 1 right). The search runs from the nearest parallax to the farthest, so a near
// surface covers what is behind it.
float4 eye_view(float2 uv, float e) {
    float lo = -1.5 * cfg.y;
    float step_size = 2.5 * cfg.y / 31.0;
    float found = uv.x - e * cfg.y * 0.5;
    float done = 0.0;
    for (int k = 0; k < 32; k++) {
        float d = lo + step_size * k;
        float x = uv.x - e * d * 0.5;
        if (done < 0.5 && parallax(float2(x, uv.y)) <= d + step_size * 0.5) {
            found = x;
            done = 1.0;
        }
    }
    return scene(float2(found, uv.y));
}

float4 post(PostIn i) {
    float e = cfg.w > 0.5 ? -1.0 : 1.0;
    int shape = int(cfg.x + 0.5);
    float2 uv = i.uv;
    if (shape == 0) {
        float right = step(0.5, uv.x);
        return eye_view(float2(uv.x * 2.0 - right, uv.y), (right > 0.5 ? 1.0 : -1.0) * e);
    }
    if (shape == 1) {
        float bottom = step(0.5, uv.y);
        return eye_view(float2(uv.x, uv.y * 2.0 - bottom), (bottom > 0.5 ? 1.0 : -1.0) * e);
    }
    if (shape == 2) {
        float4 l = eye_view(uv, -e);
        float4 r = eye_view(uv, e);
        // Half color: red from the left eye's brightness, green and blue from the right eye.
        return float4(dot(l.rgb, float3(0.299, 0.587, 0.114)), r.g, r.b, 1.0);
    }
    int2 p = int2(i.pixel);
    int odd = shape == 3 ? p.y : shape == 4 ? p.x : p.x + p.y;
    return eye_view(uv, ((odd & 1) == 1 ? 1.0 : -1.0) * e);
}
