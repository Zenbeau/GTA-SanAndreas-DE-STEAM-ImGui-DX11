.data

.code
ALIGN 16

EXTERN timer1_Flag : BYTE
EXTERN JumpBack5 : QWORD
EXTERN conditionaljumpD : QWORD

MissionTimer PROC
newmemG:
	cmp byte ptr [timer1_Flag], 0
	je codeG
	;mov [r8+rdi+051BEAE0h],ecx
	jns conditionD
	mov [r8+rdi+051BEAE0h],ebx
    jmp [JumpBack5]

codeG:
    mov [r8+rdi+051BEAE0h],ecx
	jns conditionD
	mov [r8+rdi+051BEAE0h],ebx
    jmp [JumpBack5]

conditionD:
	jmp [conditionaljumpD]

MissionTimer ENDP
END