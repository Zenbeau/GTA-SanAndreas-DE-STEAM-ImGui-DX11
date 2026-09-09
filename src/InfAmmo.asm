.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN ammo_Flag : BYTE
EXTERN JumpBack2 : QWORD
EXTERN conditionaljumpA : QWORD

InfiniteAmmo PROC
newmemE:
	cmp byte ptr [ammo_Flag], 0
	je codeE
	push rsi
    mov rsi,[moduleBase]
    cmp rdi,[rsi + 53EB720h]
    pop rsi
    jne codeE
    mov dword ptr [rbx+0Ch],9930
    mov dword ptr [rbx+08],30
    
codeE:
	cmp dword ptr [rbx+08],00
    mov dword ptr [rbx+04],00000001
    jne conditionA
    jmp [JumpBack2]
    
conditionA:
    jmp [conditionaljumpA]

InfiniteAmmo ENDP
END