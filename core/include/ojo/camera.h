/*
 * Dashboard camera geometry shared by the simulator, the detector and the dashboard.
 * Must match ml/ojo_ml/roadsim.py.
 */
#ifndef OJO_CAMERA_H
#define OJO_CAMERA_H

#define OJO_FRAME_W 192        /* pixels, 8-bit grayscale */
#define OJO_FRAME_H 128
#define OJO_CAM_HORIZON 36.0f  /* image row of the horizon */
#define OJO_CAM_F 160.0f       /* focal length in pixels */
#define OJO_CAM_HEIGHT 1.3f    /* metres above the road */
#define OJO_CAM_CX 96.0f       /* principal point, x */
#define OJO_CAM_EGO_X 1.75f    /* car drives in the right lane (metres from the centre line) */

#endif
