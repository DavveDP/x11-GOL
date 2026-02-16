#include <X11/X.h>
#include <X11/Xlib.h>
#include <X11/Xutil.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <unistd.h>

#define FPS 60
#define STEP_US ((long)((1.0 / FPS) * 1000000.0))
#define TIME_US(T) ((T).tv_sec * 1000000L + (T).tv_nsec / 1000L)

// types
typedef uint8_t  u8;
typedef uint32_t u32;
typedef int32_t  i32;

u32 white[8] = {
    0x00FFFFFF,0x00FFFFFF,0x00FFFFFF,0x00FFFFFF,
    0x00FFFFFF,0x00FFFFFF,0x00FFFFFF,0x00FFFFFF
};

u32 black[8] = {0};

u32 real_grid_size, grid_size;

/*
Outer frame of zeroes:
00000000
0######0
0######0
0######0
00000000
*/

u8 *make_grid(u32 width_inner, u32 height_inner)
{
    grid_size = width_inner * height_inner;
    real_grid_size = (width_inner + 2) * (height_inner + 2);

    u8 *grid = calloc(real_grid_size, 1);

    srand((u32)time(NULL));

    u8 *g = grid + width_inner + 3;

    for (u32 r = 0; r < height_inner; r++)
        for (u32 c = 0; c < width_inner; c++)
            g[r * (width_inner + 2) + c] = rand() & 1;

    return grid;
}

void update_and_render(
    u8 *grid,
    u32 width_inner,
    u32 height_inner,
    u32 *pixels,
    u32 width_pixels,
    u8 readMask,
    u8 writeMask)
{
    i32 dy = width_inner + 2;
    u32 px = 0;
    u32 py = 0;

    for (i32 i = 0; i < height_inner; i++) {
        for (i32 j = 0; j < width_inner; j++) {

            i32 index = i * dy + j;

            u8 neighbour_sum =
                ((grid[index - 1]      & readMask) != 0) +
                ((grid[index + 1]      & readMask) != 0) +
                ((grid[index - dy]     & readMask) != 0) +
                ((grid[index - dy - 1] & readMask) != 0) +
                ((grid[index - dy + 1] & readMask) != 0) +
                ((grid[index + dy]     & readMask) != 0) +
                ((grid[index + dy - 1] & readMask) != 0) +
                ((grid[index + dy + 1] & readMask) != 0);

            u32 *p = pixels + py + px;

            if (neighbour_sum == 3 ||
               ((grid[index] & readMask) && neighbour_sum == 2)) {

                grid[index] |= writeMask;

                for (int k = 0; k < 8; k++) {
                    memcpy(p, white, sizeof(u32) * 8);
                    p += width_pixels;
                }

            } else {

                grid[index] &= ~writeMask;

                for (int k = 0; k < 8; k++) {
                    memcpy(p, black, sizeof(u32) * 8);
                    p += width_pixels;
                }
            }

            px += 8;
        }

        px = 0;
        py += width_pixels << 3;
    }
}

int main()
{
    Display *d = XOpenDisplay(NULL);
    if (!d) {
        fprintf(stderr, "Cannot open display\n");
        return 1;
    }

    int screen = DefaultScreen(d);

    u32 width  = XDisplayWidth(d, screen);
    u32 height = XDisplayHeight(d, screen);

    u32 width_grid_inner  = width  >> 3;
    u32 height_grid_inner = height >> 3;

    u8 *grid = make_grid(width_grid_inner, height_grid_inner);

    u8 m1 = 1;
    u8 m2 = 2;
    u8 mxor = m1 ^ m2;

    u8 *grid_inner = grid + width_grid_inner + 3;

    Window w = XCreateSimpleWindow(
        d,
        RootWindow(d, screen),
        0, 0,
        width, height,
        0,
        BlackPixel(d, screen),
        BlackPixel(d, screen)
    );

    XMapWindow(d, w);
    XSelectInput(d, w, ExposureMask);

    XEvent e;
    do { XNextEvent(d, &e); } while (e.type != Expose);

    // Allocate framebuffer
    u32 *framebuffer = malloc(width * height * sizeof(u32));

    XImage *image = XCreateImage(
        d,
        DefaultVisual(d, screen),
        DefaultDepth(d, screen),
        ZPixmap,
        0,
        (char*)framebuffer,
        width,
        height,
        32,
        0
    );

    struct timespec t;
    clock_gettime(CLOCK_MONOTONIC, &t);
    long prev_us = TIME_US(t);
    long next_frame_time_us = prev_us + STEP_US;

    while (1) {

        // simulation + render into framebuffer
        update_and_render(
            grid_inner,
            width_grid_inner,
            height_grid_inner,
            framebuffer,
            width,
            m1,
            m2
        );

        // swap read/write masks
        m1 ^= mxor;
        m2 ^= mxor;

        // draw
        XPutImage(
            d,
            w,
            DefaultGC(d, screen),
            image,
            0, 0,
            0, 0,
            width,
            height
        );

        // timing (original logic preserved, but safe)
        clock_gettime(CLOCK_MONOTONIC, &t);
        long curr_us = TIME_US(t);

        long sleep_time = next_frame_time_us - curr_us;

        if (sleep_time > 0)
            usleep(sleep_time);
        else
            next_frame_time_us = curr_us;

        next_frame_time_us += STEP_US;
        prev_us = curr_us;
    }

    XDestroyImage(image);  // also frees framebuffer
    free(grid);
    XCloseDisplay(d);

    return 0;
}

