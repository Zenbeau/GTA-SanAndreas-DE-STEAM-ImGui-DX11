.data

.code
ALIGN 16

EXTERN JumpBack8 : QWORD
EXTERN OrderStuff : PROC

MainThread3 PROC
newmemI:
	push rax
    push rbx
    push rcx
    push rdx
    push rdi
    push rsi
    push rbp
    push r8
    push r9
    push r10
    push r11
    push r12
    push r13
    push r14
    push r15
    sub rsp,20h
    call OrderStuff
    add rsp,20h
    pop r15
    pop r14
    pop r13
    pop r12
    pop r11
    pop r10
    pop r9
    pop r8
    pop rbp
    pop rsi
    pop rdi
    pop rdx
    pop rcx
    pop rbx
    pop rax

codeI:
	mov [rsp+20h],rbx
    push rbp
    push rsi
    push rdi
    push r12
    push r13
    push r14
    jmp [JumpBack8]

MainThread3 ENDP
END