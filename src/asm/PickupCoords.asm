.data

.code
ALIGN 16

EXTERN moduleBase : QWORD
EXTERN JumpBack9 : QWORD
EXTERN Horseshoe_Coords : QWORD
EXTERN Oyster_Coords : QWORD
EXTERN Rampage_Coords : QWORD
EXTERN moduleAddressA : QWORD

PickupCoords PROC
newmemH:
	cmp dword ptr [rdx+2ACh],0BF800000h
	je Horseshoe
	;cmp dword ptr [rdx+244h],80000000h
	;je Oyster
	;cmp dword ptr [rdx+244h],80000000h
	;je Rampage
	jmp codeH
	
Horseshoe:
	mov [Horseshoe_Coords],rdx
	jmp codeH

Oyster:
	;mov [Oyster_Coords],rdx
	;jmp codeH

Rampage:
	;mov [Rampage_Coords],rdx
	;jmp codeH

codeH:
	movsd xmm1,qword ptr [rdx]
	
	push rax
	mov rax,moduleAddressA
	subss xmm1,dword ptr [rax]
	pop rax
	mov eax,[rdx+08]

    jmp [JumpBack9]

PickupCoords ENDP
END