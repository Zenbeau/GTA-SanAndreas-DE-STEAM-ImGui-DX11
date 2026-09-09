.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN DamageMultiplier_Flag : BYTE
EXTERN JumpBack1_1 : QWORD
EXTERN Dmg_Multiplier : DWORD
EXTERN conditionaljumpB : QWORD

OHK_Armor PROC
newmemB:
	cmp [DamageMultiplier_Flag],0
	je codeB
		
	push rcx
	push rdx
	mov rcx,[moduleBase]
	mov rdx,[rsp+0B8h]		  ; put damager in rdx register
	cmp rbx,[rcx + 53EB720h]  ; Check if victim is the player.
	je point_A				  ; If victim = player, jump to original code.
	cmp rdx,[rcx + 53EB720h]  ; Check if damager is the player.
	pop rdx
	pop rcx
	jne codeB				  ; If damager != player, jump to original code.
	
	comiss xmm0,xmm1
	ja conditionB
	movss dword ptr [rdi+04],xmm0
	movss xmm0,dword ptr [rbx+774h]

	movss xmm1, dword ptr [rsi+08]
	mulss xmm1, dword ptr [Dmg_Multiplier]
	movss dword ptr [rsi+08], xmm1
	jmp [JumpBack1_1]

point_A:
	pop rdx
	pop rcx

codeB:
    comiss xmm0,xmm1
	ja conditionB
	movss dword ptr [rdi+04],xmm0
	movss xmm0,dword ptr [rbx+774h]
	jmp [JumpBack1_1]

conditionB:
  jmp [conditionaljumpB]

OHK_Armor ENDP
END