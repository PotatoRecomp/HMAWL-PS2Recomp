#pragma once

// A finger drawn over the right half of a phone's screen moves the camera. Kept in settings.toml.
extern bool swipe_camera;
extern float swipe_speed;

bool camera_swipe(float x, float y); // it went this far, in screen heights, right and down. False: it is off
