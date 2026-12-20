// The module has no C library, whose marker this is: the compiler asks for it in every file that uses floating point.
extern "C" int _fltused = 0;
// Called by functions whose frame is larger than a page: touches the pages of the stack one by one, so that Windows' guard page moves along. rax: the size; all other registers are kept. Part of the C library,
// which this module does not have.
__asm__(R"(
    .globl __chkstk
__chkstk:
    sub rsp, 16
    mov qword ptr [rsp], r10
    mov qword ptr [rsp + 8], r11
    xor r11d, r11d
    lea r10, [rsp + 24]
    sub r10, rax
    cmovb r10, r11
    mov r11, qword ptr gs:[16]
    cmp r10, r11
    jae chkstk_done
    and r10, -4096
chkstk_page:
    lea r11, [r11 - 4096]
    mov byte ptr [r11], 0
    cmp r10, r11
    jne chkstk_page
chkstk_done:
    mov r10, qword ptr [rsp]
    mov r11, qword ptr [rsp + 8]
    add rsp, 16
    ret
)");
