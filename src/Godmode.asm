.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN godmode_Flag : BYTE
EXTERN JumpBack0 : QWORD

Godmode PROC
newmemA:
	cmp byte ptr [godmode_Flag], 0
	je codeA

	push rsi
	mov rsi, [moduleBase]
	cmp rdx, [rsi + 53EB720h]
	pop rsi
	jne codeA
	
	;push rsi
	;mov rsi,[rdx+718h]  ;max health
	;mov [rdx+714h],rsi  ;move max health into current health
	;pop rsi
		
	ret

codeA:
	mov rax,rsp
	mov [rax+018h],rbx
	mov [rax+020h],rsi
	push rbp
	push rdi
	push r14
    jmp [JumpBack0]

Godmode ENDP
END