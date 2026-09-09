.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN rotation_Flag : BYTE
EXTERN JumpBack7 : QWORD
EXTERN conditionaljumpC : QWORD

FreezeRotation PROC
newmemH:
    cmp byte ptr [rotation_Flag], 0
	je codeH
	push rsi
	mov rsi, [moduleBase]
	cmp rcx, [rsi + 53CFB88h]
	pop rsi
	jne codeH
	ret

codeH:
    sub rsp,048h
	test dword ptr [rcx+78h],00002000h
	je conditionC
	xor eax,eax
    jmp [JumpBack7]

conditionC:
    jmp qword ptr [conditionaljumpC]

FreezeRotation ENDP
END