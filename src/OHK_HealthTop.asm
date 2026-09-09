.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN ohk_Flag : BYTE
EXTERN DamageMultiplier_Flag : BYTE
EXTERN JumpBack1 : QWORD
EXTERN Dmg_Val : DWORD
EXTERN Dmg_Multiplier : DWORD

OneHitKill PROC
newmemB:
	cmp [ohk_Flag],0
	jne ohk
	cmp [DamageMultiplier_Flag],0
	jne DmgMultiplier
	jmp codeB

ohk:
	push rcx
	mov rcx,[moduleBase]
	cmp rdx,[rcx + 53E28B0h]
	pop rcx
	je codeB

	movss xmm0, [Dmg_Val]
	movss xmm1, dword ptr [r8+04]
	subss xmm1, xmm0
	movss dword ptr [r8+04], xmm1
	jmp codeB

DmgMultiplier:
	push rcx
	mov rcx,[moduleBase]
	cmp rdx,[rcx + 53E28B0h]
	pop rcx
	je codeB

	movss xmm0, [Dmg_Multiplier]
	movss xmm1,dword ptr [rcx+08]
	mulss xmm1, xmm0
	movss dword ptr [rcx+08], xmm1

	jmp codeB

codeB:
	push rdi
	sub rsp,050h
	cmp dword ptr [rdx+7E0h],01
	movzx ebp,r9b
	jmp [JumpBack1]

OneHitKill ENDP
END