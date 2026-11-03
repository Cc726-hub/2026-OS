    .section .rodata.user_image,"a"
    .balign 16
    .global user_image_start, user_image_end
user_image_start:
    .incbin USER_IMAGE
user_image_end:
