# Display 

1. **`display` (Video Mode Owner):**
   * Configures the output hardware (CRTC and palette) via `display_command(CMD_SET_CONFIG, &mode)` — setting width, height, color depth (`bpp`), and allocating framebuffers of the required size (64 KB for `320×200×8bpp`).
   * Reports the currently active video mode to all other components via `display_command(CMD_GET_CONFIG, &mode)`.

2. **`Screen Manager` (Coordinator):**
   * Queries the current mode from `display` (or switches the mode when opening/activating a screen).
   * Automatically populates the current `fb_pitch` (row stride), `fb_fmt` (pixel format / color depth), and `fb_page` (back buffer page) into the GPU call arguments, decoupling the application from hardware specifics.

3. **`gpu` (Pure Executor):**
   * Does not select or modify the video mode — it simply renders pixels into the specified page (`fb_page`) using the row stride (`fb_pitch`) and pixel format (`fb_fmt`) passed in the command packet.
