/* gpu_choice.h  --  laptops with two graphics chips: which one draws. See spec/gpu_choice.c. */
#ifndef GPU_CHOICE_H
#define GPU_CHOICE_H

int  gpu_choice_two(void);                  /* 1 = there is a second one, beside that of the screen */
int  gpu_choice_begin(int strong);          /* before SDL. 1 = it only draws in a window of X11 */
void gpu_choice_failed(void);               /* no picture: starts the program again without it, or returns if it was not asked for */

#endif
