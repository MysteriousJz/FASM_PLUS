; =============================================================================
; FASM_PLUS OS Core — BOOT_PROTOCOL.INC
; Multiboot constants and header emission only. This file has no dependencies
; and may be included at the start of an image before the architecture core.
; The header stays inside the loader's 8 KiB scan window as the kernel grows.
; =============================================================================

if ~ definite FP_BOOT_PROTOCOL_INC
FP_BOOT_PROTOCOL_INC = 1

MB1_MAGIC       = 0x1BADB002
MB1_ENTRY_MAGIC = 0x2BADB002
MB2_MAGIC       = 0xE85250D6
MB2_ARCH_I386   = 0
MB2_ENTRY_MAGIC = 0x36D76289

if ~ definite FP_MB2_HEADER
FP_MB2_HEADER = 0
end if
if ~ definite FP_HAS_DISPLAY
FP_HAS_DISPLAY = 0
end if

MB2_REQ_WIDTH  = 1024
MB2_REQ_HEIGHT = 768
MB2_REQ_DEPTH  = 32

macro FP_MULTIBOOT_HEADER
{
  if FP_MB2_HEADER
align 8
fp$mb_header_start:
	dd MB2_MAGIC
	dd MB2_ARCH_I386
	dd fp$mb_header_end - fp$mb_header_start
	dd -(MB2_MAGIC + MB2_ARCH_I386 + (fp$mb_header_end - fp$mb_header_start))
align 8
	dw 5
	dw 0
	dd 20
	dd MB2_REQ_WIDTH
	dd MB2_REQ_HEIGHT
	dd MB2_REQ_DEPTH
align 8
	dw 0
	dw 0
	dd 8
fp$mb_header_end:
  else
align 4
fp$mb_header_start:
	dd MB1_MAGIC
	dd 0
	dd -(MB1_MAGIC + 0)
fp$mb_header_end:
  end if
}

end if ; FP_BOOT_PROTOCOL_INC
