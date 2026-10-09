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
	push rdx
	mov rcx,[moduleBase]
	mov rdx,[rsp+118h]
	cmp rbx,[rcx + 53EB720h]  ; Check if victim is the player.
	je point_A				  ; If victim = player, jump to original code.
	cmp rdx,[rcx + 53EB720h]  ; Check if damager is the player.
	pop rdx
	pop rcx
	jne codeB				  ; If damager != player, jump to original code.
	
SuperDamage:
	subss xmm0,dword ptr [rdi+08]
	subss xmm0, [Dmg_Val]
	movss dword ptr [rbx+76Ch],xmm0
	test bpl,bpl
	jmp [JumpBack1]

DmgMultiplier:
	push rcx
	push rdx
	mov rcx,[moduleBase]
	mov rdx,[rsp+118h]		  ; put damager in rdx register
	cmp rbx,[rcx + 53EB720h]  ; Check if victim is the player.
	je point_A				  ; If victim = player, jump to original code.
	cmp rdx,[rcx + 53EB720h]  ; Check if damager is the player.
	pop rdx
	pop rcx
	jne codeB				  ; If damager != player, jump to original code.

	movss xmm1, dword ptr [rdi+08]
	mulss xmm1, dword ptr [Dmg_Multiplier]
	movss dword ptr [rdi+08], xmm1  ; damage multiplied here
	jmp codeB

point_A:
	pop rdx
	pop rcx

codeB:
	subss xmm0,dword ptr [rdi+08]
	movss dword ptr [rbx+76Ch],xmm0
	test bpl,bpl
	jmp [JumpBack1]

OneHitKill ENDP
END