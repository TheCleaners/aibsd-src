#include "nv_push_clc8b5.h"

#include <stdio.h>

#include "util/u_math.h"





const char *P_PARSE_NVC7B5_MTHD(uint16_t idx) ATTRIBUTE_COLD;
void P_DUMP_NVC7B5_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                                   const char *prefix) ATTRIBUTE_COLD;

const char*
P_PARSE_NVC8B5_MTHD(uint16_t idx)
{
    switch (idx) {

  
    default:

    return P_PARSE_NVC7B5_MTHD(idx);

                case NVC8B5_SET_MONITORED_FENCE_SIGNAL_ADDR_BASE_UPPER:
        return "NVC8B5_SET_MONITORED_FENCE_SIGNAL_ADDR_BASE_UPPER";
        case NVC8B5_SET_SEMAPHORE_A:
        return "NVC8B5_SET_SEMAPHORE_A";
            case NVC8B5_SET_RENDER_ENABLE_A:
        return "NVC8B5_SET_RENDER_ENABLE_A";
                    case NVC8B5_LAUNCH_DMA:
        return "NVC8B5_LAUNCH_DMA";
    case NVC8B5_OFFSET_IN_UPPER:
        return "NVC8B5_OFFSET_IN_UPPER";
        case NVC8B5_OFFSET_OUT_UPPER:
        return "NVC8B5_OFFSET_OUT_UPPER";
                        case NVC8B5_SET_SECURE_COPY_MODE:
        return "NVC8B5_SET_SECURE_COPY_MODE";
    case NVC8B5_SET_DECRYPT_AUTH_TAG_COMPARE_ADDR_UPPER:
        return "NVC8B5_SET_DECRYPT_AUTH_TAG_COMPARE_ADDR_UPPER";
    case NVC8B5_SET_DECRYPT_AUTH_TAG_COMPARE_ADDR_LOWER:
        return "NVC8B5_SET_DECRYPT_AUTH_TAG_COMPARE_ADDR_LOWER";
    case NVC8B5_SET_ENCRYPT_AUTH_TAG_ADDR_UPPER:
        return "NVC8B5_SET_ENCRYPT_AUTH_TAG_ADDR_UPPER";
    case NVC8B5_SET_ENCRYPT_AUTH_TAG_ADDR_LOWER:
        return "NVC8B5_SET_ENCRYPT_AUTH_TAG_ADDR_LOWER";
    case NVC8B5_SET_ENCRYPT_IV_ADDR_UPPER:
        return "NVC8B5_SET_ENCRYPT_IV_ADDR_UPPER";
    case NVC8B5_SET_ENCRYPT_IV_ADDR_LOWER:
        return "NVC8B5_SET_ENCRYPT_IV_ADDR_LOWER";
    case NVC8B5_SET_MEMORY_SCRUB_PARAMETERS:
        return "NVC8B5_SET_MEMORY_SCRUB_PARAMETERS";
                                                                                
    }
}

void
P_DUMP_NVC8B5_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                         const char *prefix)
{
    UNUSED uint32_t parsed;
    switch (idx) {

  
    default:

    P_DUMP_NVC7B5_MTHD_DATA(fp, idx, data, prefix);
    break;

              
    case NVC8B5_SET_MONITORED_FENCE_SIGNAL_ADDR_BASE_UPPER:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
      
    case NVC8B5_SET_SEMAPHORE_A:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
          
    case NVC8B5_SET_RENDER_ENABLE_A:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                  
    case NVC8B5_LAUNCH_DMA:

    
        parsed = (data >> 0) & ((1u << 2) - 1);
        fprintf(fp, "%s.DATA_TRANSFER_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_DATA_TRANSFER_TYPE_NONE:
            fprintf(fp, "NONE\n");
            break;
        case NVC8B5_LAUNCH_DMA_DATA_TRANSFER_TYPE_PIPELINED:
            fprintf(fp, "PIPELINED\n");
            break;
        case NVC8B5_LAUNCH_DMA_DATA_TRANSFER_TYPE_NON_PIPELINED:
            fprintf(fp, "NON_PIPELINED\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 2) & ((1u << 1) - 1);
        fprintf(fp, "%s.FLUSH_ENABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_FLUSH_ENABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_FLUSH_ENABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 25) & ((1u << 1) - 1);
        fprintf(fp, "%s.FLUSH_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_FLUSH_TYPE_SYS:
            fprintf(fp, "SYS\n");
            break;
        case NVC8B5_LAUNCH_DMA_FLUSH_TYPE_GL:
            fprintf(fp, "GL\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 3) & ((1u << 2) - 1);
        fprintf(fp, "%s.SEMAPHORE_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_TYPE_NONE:
            fprintf(fp, "NONE\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_TYPE_RELEASE_SEMAPHORE_NO_TIMESTAMP:
            fprintf(fp, "RELEASE_SEMAPHORE_NO_TIMESTAMP\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_TYPE_RELEASE_SEMAPHORE_WITH_TIMESTAMP:
            fprintf(fp, "RELEASE_SEMAPHORE_WITH_TIMESTAMP\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_TYPE_RELEASE_CONDITIONAL_INTR_SEMAPHORE:
            fprintf(fp, "RELEASE_CONDITIONAL_INTR_SEMAPHORE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 5) & ((1u << 2) - 1);
        fprintf(fp, "%s.INTERRUPT_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_INTERRUPT_TYPE_NONE:
            fprintf(fp, "NONE\n");
            break;
        case NVC8B5_LAUNCH_DMA_INTERRUPT_TYPE_BLOCKING:
            fprintf(fp, "BLOCKING\n");
            break;
        case NVC8B5_LAUNCH_DMA_INTERRUPT_TYPE_NON_BLOCKING:
            fprintf(fp, "NON_BLOCKING\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 7) & ((1u << 1) - 1);
        fprintf(fp, "%s.SRC_MEMORY_LAYOUT = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SRC_MEMORY_LAYOUT_BLOCKLINEAR:
            fprintf(fp, "BLOCKLINEAR\n");
            break;
        case NVC8B5_LAUNCH_DMA_SRC_MEMORY_LAYOUT_PITCH:
            fprintf(fp, "PITCH\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 8) & ((1u << 1) - 1);
        fprintf(fp, "%s.DST_MEMORY_LAYOUT = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_DST_MEMORY_LAYOUT_BLOCKLINEAR:
            fprintf(fp, "BLOCKLINEAR\n");
            break;
        case NVC8B5_LAUNCH_DMA_DST_MEMORY_LAYOUT_PITCH:
            fprintf(fp, "PITCH\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 9) & ((1u << 1) - 1);
        fprintf(fp, "%s.MULTI_LINE_ENABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_MULTI_LINE_ENABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_MULTI_LINE_ENABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 10) & ((1u << 1) - 1);
        fprintf(fp, "%s.REMAP_ENABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_REMAP_ENABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_REMAP_ENABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 11) & ((1u << 1) - 1);
        fprintf(fp, "%s.FORCE_RMWDISABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_FORCE_RMWDISABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_FORCE_RMWDISABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 12) & ((1u << 1) - 1);
        fprintf(fp, "%s.SRC_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SRC_TYPE_VIRTUAL:
            fprintf(fp, "VIRTUAL\n");
            break;
        case NVC8B5_LAUNCH_DMA_SRC_TYPE_PHYSICAL:
            fprintf(fp, "PHYSICAL\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 13) & ((1u << 1) - 1);
        fprintf(fp, "%s.DST_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_DST_TYPE_VIRTUAL:
            fprintf(fp, "VIRTUAL\n");
            break;
        case NVC8B5_LAUNCH_DMA_DST_TYPE_PHYSICAL:
            fprintf(fp, "PHYSICAL\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 14) & ((1u << 4) - 1);
        fprintf(fp, "%s.SEMAPHORE_REDUCTION = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_IMIN:
            fprintf(fp, "IMIN\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_IMAX:
            fprintf(fp, "IMAX\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_IXOR:
            fprintf(fp, "IXOR\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_IAND:
            fprintf(fp, "IAND\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_IOR:
            fprintf(fp, "IOR\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_IADD:
            fprintf(fp, "IADD\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_INC:
            fprintf(fp, "INC\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_DEC:
            fprintf(fp, "DEC\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_INVALIDA:
            fprintf(fp, "INVALIDA\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_INVALIDB:
            fprintf(fp, "INVALIDB\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_FADD:
            fprintf(fp, "FADD\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_FMIN:
            fprintf(fp, "FMIN\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_FMAX:
            fprintf(fp, "FMAX\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_INVALIDC:
            fprintf(fp, "INVALIDC\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_INVALIDD:
            fprintf(fp, "INVALIDD\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_INVALIDE:
            fprintf(fp, "INVALIDE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 18) & ((1u << 1) - 1);
        fprintf(fp, "%s.SEMAPHORE_REDUCTION_SIGN = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_SIGN_SIGNED:
            fprintf(fp, "SIGNED\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_SIGN_UNSIGNED:
            fprintf(fp, "UNSIGNED\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 19) & ((1u << 1) - 1);
        fprintf(fp, "%s.SEMAPHORE_REDUCTION_ENABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_ENABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_REDUCTION_ENABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 20) & ((1u << 2) - 1);
        fprintf(fp, "%s.COPY_TYPE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_COPY_TYPE_PROT2PROT:
            fprintf(fp, "PROT2PROT\n");
            break;
        case NVC8B5_LAUNCH_DMA_COPY_TYPE_SECURE:
            fprintf(fp, "SECURE\n");
            break;
        case NVC8B5_LAUNCH_DMA_COPY_TYPE_NONPROT2NONPROT:
            fprintf(fp, "NONPROT2NONPROT\n");
            break;
        case NVC8B5_LAUNCH_DMA_COPY_TYPE_RESERVED:
            fprintf(fp, "RESERVED\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 22) & ((1u << 1) - 1);
        fprintf(fp, "%s.VPRMODE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_VPRMODE_VPR_NONE:
            fprintf(fp, "VPR_NONE\n");
            break;
        case NVC8B5_LAUNCH_DMA_VPRMODE_VPR_VID2VID:
            fprintf(fp, "VPR_VID2VID\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 23) & ((1u << 1) - 1);
        fprintf(fp, "%s.MEMORY_SCRUB_ENABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_MEMORY_SCRUB_ENABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_MEMORY_SCRUB_ENABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 24) & ((1u << 1) - 1);
        fprintf(fp, "%s.RESERVED_START_OF_COPY = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
    
        parsed = (data >> 26) & ((1u << 1) - 1);
        fprintf(fp, "%s.DISABLE_PLC = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_DISABLE_PLC_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_LAUNCH_DMA_DISABLE_PLC_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 27) & ((1u << 1) - 1);
        fprintf(fp, "%s.SEMAPHORE_PAYLOAD_SIZE = ", prefix);
        switch (parsed) {
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_PAYLOAD_SIZE_ONE_WORD:
            fprintf(fp, "ONE_WORD\n");
            break;
        case NVC8B5_LAUNCH_DMA_SEMAPHORE_PAYLOAD_SIZE_TWO_WORD:
            fprintf(fp, "TWO_WORD\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 28) & ((1u << 4) - 1);
        fprintf(fp, "%s.RESERVED_ERR_CODE = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_OFFSET_IN_UPPER:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
      
    case NVC8B5_OFFSET_OUT_UPPER:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                      
    case NVC8B5_SET_SECURE_COPY_MODE:

    
        parsed = (data >> 0) & ((1u << 1) - 1);
        fprintf(fp, "%s.MODE = ", prefix);
        switch (parsed) {
        case NVC8B5_SET_SECURE_COPY_MODE_MODE_ENCRYPT:
            fprintf(fp, "ENCRYPT\n");
            break;
        case NVC8B5_SET_SECURE_COPY_MODE_MODE_DECRYPT:
            fprintf(fp, "DECRYPT\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
        break;
  
    case NVC8B5_SET_DECRYPT_AUTH_TAG_COMPARE_ADDR_UPPER:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_SET_DECRYPT_AUTH_TAG_COMPARE_ADDR_LOWER:

    
        parsed = data;
        fprintf(fp, "%s.LOWER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_SET_ENCRYPT_AUTH_TAG_ADDR_UPPER:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_SET_ENCRYPT_AUTH_TAG_ADDR_LOWER:

    
        parsed = data;
        fprintf(fp, "%s.LOWER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_SET_ENCRYPT_IV_ADDR_UPPER:

    
        parsed = (data >> 0) & ((1u << 25) - 1);
        fprintf(fp, "%s.UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_SET_ENCRYPT_IV_ADDR_LOWER:

    
        parsed = data;
        fprintf(fp, "%s.LOWER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC8B5_SET_MEMORY_SCRUB_PARAMETERS:

    
        parsed = (data >> 0) & ((1u << 1) - 1);
        fprintf(fp, "%s.DISCARDABLE = ", prefix);
        switch (parsed) {
        case NVC8B5_SET_MEMORY_SCRUB_PARAMETERS_DISCARDABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC8B5_SET_MEMORY_SCRUB_PARAMETERS_DISCARDABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
        break;
                                                                                    }
}
