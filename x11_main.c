#include <X11/X.h>
#include <X11/Xlib.h>
#include <X11/extensions/XShm.h>
#include <bits/time.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/ipc.h>
#include <sys/shm.h>
#include <time.h>
#include <unistd.h>


#define FPS 60 // pass as cmd
#define STEP_US ((float)1/(FPS) * 1000000)
#define TIME_US(T) (T.tv_sec * 1000000 + T.tv_nsec / 1000)

// constants
typedef uint8_t u8;
typedef uint16_t u16;
typedef uint32_t u32;
typedef uint64_t u64;

typedef int8_t i8;
typedef int16_t i16;
typedef int32_t i32;
typedef int64_t i64;

u32 white[8] = {0x00FFFFFF, 0x00FFFFFF, 0x00FFFFFF, 0x00FFFFFF,
                0x00FFFFFF, 0x00FFFFFF, 0x00FFFFFF, 0x00FFFFFF};
u32 black[8];

u32 real_grid_size, grid_size;

/*  Outer frame of zeroes. "Real width is width_inner + 2"
 *  00000000
 *  0######0
 *  0######0
 *  0######0
 *  0######0
 *  0######0
 *  00000000
 */
u8 *make_grid(u32 width_inner, u32 height_inner) {
  grid_size = width_inner * height_inner;
  real_grid_size = (width_inner + 2) * (height_inner + 2);
  u8 *grid = (u8 *)malloc(real_grid_size);
  srand((i32)time(NULL));
  u8 *g = grid + width_inner + 3;
  for (u32 r = 0; r < height_inner; r++) {
    for (u32 c = 0; c < width_inner; c++) {
      g[r * (width_inner + 2) + c] = ((u8)rand()) & 0x01;
    }
  }
  return grid;
}

void update_and_render(u8 *grid, u32 width_inner, u32 height_inner, u32* pixels, u32 width_pixels, u8 readMask,
            u8 writeMask) {
  i32 dy = width_inner + 2;
  u32 px = 0, py = 0;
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


      // GOL ruleset
      if (neighbour_sum == 3 || ((grid[index] & readMask) != 0 && neighbour_sum == 2)) {
        grid[index] |= writeMask;
        // draw white
        u32 *p = pixels + py + px;
        for (i32 i = 0; i < 8; i++) {
          memcpy(p, white, sizeof(u32) * 8);
          p += width_pixels;
        }
      } else {
        grid[index] &= ~writeMask;
        // draw black
        u32 *p = pixels + py + px;
        for (i32 i = 0; i < 8; i++) {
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

i32 main() {
  Display *d = XOpenDisplay(NULL);
  u32 width = (u32)XDisplayWidth(d, 0);
  u32 height = (u32)XDisplayHeight(d, 0);
  // Create grid
  u32 width_grid_inner = width >> 3;
  u32 height_grid_inner = height >> 3;
  u8 *grid = make_grid(width_grid_inner, height_grid_inner);
  u8 m1 = 1; u8 m2 = 2; u8 mxor = m1 ^ m2;
  u8* grid_inner = grid + width_grid_inner + 3;

  // Create window
  Window w = XCreateSimpleWindow(d, DefaultRootWindow(d), 0, 0, width, height,
                                 1, WhitePixel(d, 0), BlackPixel(d, 0));
  XMapWindow(d, w);

  // Create shared memeory frame buffer
  XShmSegmentInfo shminfo;
  XImage *image = XShmCreateImage(d, DefaultVisual(d, 0), 24, ZPixmap, 0,
                                  &shminfo, width, height);
  shminfo.shmid =
      shmget(IPC_PRIVATE, width * height * 4, IPC_CREAT | 0666);
  shminfo.shmaddr = shmat(shminfo.shmid, NULL, 0);
  shminfo.readOnly = False;

  image->data = shminfo.shmaddr;

  XShmAttach(d, &shminfo);

  XSelectInput(d, w, ExposureMask | StructureNotifyMask);

  // wait for window to show up, else putimage gets ignored
  XEvent e;
  for (;;) {
    XNextEvent(d, &e);
    if (e.type == Expose)
      break;
  }


  // start timing
  struct timespec t;
  long prev_us, curr_us;
  clock_gettime(CLOCK_MONOTONIC, &t);
  prev_us = TIME_US(t);
  long next_frame_time_us = prev_us + STEP_US;


  // Main loop
  char quit = 0;
  while (!quit) {
    while (XPending(d) > 0) {
      XNextEvent(d, &e);
      switch (e.type) {
      // handle window resize, todo
      case ConfigureNotify: {
        //width = e.xconfigure.width;
        //height = e.xconfigure.height;
      } break;
      }
    }
    // sim
    update_and_render(grid_inner, width_grid_inner, height_grid_inner, (u32*)image->data, width, m1, m2);
    // swap masks
    m1 ^= mxor;
    m2 ^= mxor;
    // draw
    XShmPutImage(d, w, DefaultGC(d, 0), image, 0, 0, 0, 0, width, height,
                 False);

    clock_gettime(CLOCK_MONOTONIC, &t);
    long curr_us = TIME_US(t);
    long elapsed_us = curr_us - prev_us;
    printf("Elapsed: %lu us\n", elapsed_us);
    usleep(next_frame_time_us - curr_us);
    next_frame_time_us += STEP_US;
    prev_us = curr_us;
  }

  XFlush(d);

  free(grid);
  XShmDetach(d, &shminfo);
  shmdt(shminfo.shmaddr);
  shmctl(shminfo.shmid, IPC_RMID, 0);
  XCloseDisplay(d);

  return 0;
}
