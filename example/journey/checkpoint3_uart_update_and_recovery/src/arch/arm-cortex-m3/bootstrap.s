// Well, Our Journey Bootstrap from here :_
// When Machine Ask for A Reset, including the bootstrap
// PC Points to the Reset Handler, Puts by the linker

// using unified asm, im lazy to differ the syntax :)
.syntax unified
.cpu cortex-m3
.thumb

// This Section we specified to KEEP
// in the linker scripts
.section .vectors, "a"
// OK, place where we store at the TOP of the RAM address
// Think it as uint32_t here :)
.word _estack // uint32_t kEstack = address_of(RAM) + sizeof(RAM);
.word Reset_Handler // uint32_t Reset_Handler = AddressOfChipEntry

// The two words above are the whole vector table. Everything from here on is code,
// so leave .vectors and switch into .text before the handler starts.
.section .text
// Mark the label below as a Thumb function. That is what puts bit0 = 1 into
// the address stored in the vector table. Miss it and it locks up at reset.
.thumb_func
// Export the name: ENTRY(Reset_Handler) in the linker script only sees global symbols.
.global Reset_Handler
Reset_Handler: // OK, here we get the texts
    // Step 1: Migrate the Data located in flash to the RAM
    
    // R0 stores the Start Position of .data located in flash
    ldr r0, =_sidata // uint32_t pData = kBeginAddressDataInFlash

    // R1 R2 stores the place of the data positions
    // | |========| | <- Datas, which is Aligned with 4bytes  
    /* 
        Well, We can explain this by:
        uint32_t start = kBeginAddressExpectedForDataInRAM
        uint32_t end = kEndAddressExpectedForDataInRAM
    */
    ldr r1, =_sdata
    ldr r2, =_edata

/*
    uint32_t index = start
    while(index != end) {
        *start = *pData
        pData++;
        index++;
    } 
 */
CopyBytesOfData:
    cmp r1, r2
    // If Start Is End, Then we finish the Migrations, Stop
    // And Goto Clean BSS as second Stage
    bcs CleanBssStart
    // Oh, Complex Instruction, 
    // after we load the data R0 points to to R3 Register
    // we Add R0 with 4, let R0 points to next generations
    ldr r3, [r0], #4 
    // Store Also
    str r3, [r1], #4
    b CopyBytesOfData // Finish this session
CleanBssStart:
    ldr r1, =_sbss
    ldr r2, =_ebss
    movs r3, #0    
ContinueClean:
    cmp r1, r2
    bcs BootStrap // Equal? We finish clean the BSS lol
    str r3, [r1], #4 // Well, Place it with 0
    b ContinueClean
BootStrap:
    bl boot_strap_main // Good, Go Main, As the entry

FailedFromMain:
    b FailedFromMain // Dead here

