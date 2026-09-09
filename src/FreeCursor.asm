.data

.code
ALIGN 16

EXTERN ShowMenu : BYTE
EXTERN JumpBack6 : QWORD

FreeCursor PROC
newmemC:
	cmp byte ptr [ShowMenu], 0
	je codeC
	ret

codeC:
	mov [rsp+10h],rbx
    mov [rsp+18h],rsi
    push rdi
    sub rsp,20h
    jmp [JumpBack6]

FreeCursor ENDP
END