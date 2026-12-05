#include "nv_push_cla197.h"

#include <stdio.h>

#include "util/u_math.h"





const char *P_PARSE_NVA097_MTHD(uint16_t idx) ATTRIBUTE_COLD;
void P_DUMP_NVA097_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                                   const char *prefix) ATTRIBUTE_COLD;

const char*
P_PARSE_NVA197_MTHD(uint16_t idx)
{
    switch (idx) {

  
    default:

    return P_PARSE_NVA097_MTHD(idx);

                                                                                                                                                                                                                                                    case NVA197_SET_GLOBAL_LOAD_VIA_TEXTURE:
        return "NVA197_SET_GLOBAL_LOAD_VIA_TEXTURE";
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            case NVA197_SET_SM_QUADRANT_SELECTION_CONTROL:
        return "NVA197_SET_SM_QUADRANT_SELECTION_CONTROL";
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                            
    }
}

void
P_DUMP_NVA197_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                         const char *prefix)
{
    UNUSED uint32_t parsed;
    switch (idx) {

  
    default:

    P_DUMP_NVA097_MTHD_DATA(fp, idx, data, prefix);
    break;

                                                                                                                                                                                                                                                  
    case NVA197_SET_GLOBAL_LOAD_VIA_TEXTURE:

    
        parsed = (data >> 0) & ((1u << 1) - 1);
        fprintf(fp, "%s.ENABLE = ", prefix);
        switch (parsed) {
        case NVA197_SET_GLOBAL_LOAD_VIA_TEXTURE_ENABLE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVA197_SET_GLOBAL_LOAD_VIA_TEXTURE_ENABLE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 4) & ((1u << 20) - 1);
        fprintf(fp, "%s.HEADER_INDEX = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                          
    case NVA197_SET_SM_QUADRANT_SELECTION_CONTROL:

    
        parsed = (data >> 0) & ((1u << 8) - 1);
        fprintf(fp, "%s.MAX_PIXEL_WARPS = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                                }
}
