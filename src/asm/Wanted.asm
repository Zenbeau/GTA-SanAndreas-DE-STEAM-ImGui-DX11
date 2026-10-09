.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN wanted_Flag : BYTE
EXTERN JumpBack3 : QWORD

wanted1 PROC
newmemF:
	;pushf
    cmp byte ptr [wanted_Flag], 0
	je codeF
    ;popf
    cmp dword ptr [rcx+02Ch],0
    jne codeF
    ret
    
codeF:
    ;popf
    mov [rsp+08h],rbx
    mov [rsp+010h],rbp
    mov [rsp+018h],rsi
    jmp [JumpBack3]

wanted1 ENDP
END