#include "nv_push_clc1c0.h"

#include <stdio.h>

#include "util/u_math.h"





const char *P_PARSE_NVB1C0_MTHD(uint16_t idx) ATTRIBUTE_COLD;
void P_DUMP_NVB1C0_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                                   const char *prefix) ATTRIBUTE_COLD;

const char*
P_PARSE_NVC1C0_MTHD(uint16_t idx)
{
    switch (idx) {

  
    default:

    return P_PARSE_NVB1C0_MTHD(idx);

                                                    case NVC1C0_FE_ATOMIC_SEQUENCE_BEGIN:
        return "NVC1C0_FE_ATOMIC_SEQUENCE_BEGIN";
    case NVC1C0_FE_ATOMIC_SEQUENCE_END:
        return "NVC1C0_FE_ATOMIC_SEQUENCE_END";
                    case NVC1C0_OFFSET_OUT_UPPER:
        return "NVC1C0_OFFSET_OUT_UPPER";
                                case NVC1C0_SET_DST_ORIGIN_BYTES_X:
        return "NVC1C0_SET_DST_ORIGIN_BYTES_X";
    case NVC1C0_SET_DST_ORIGIN_SAMPLES_Y:
        return "NVC1C0_SET_DST_ORIGIN_SAMPLES_Y";
                                                                                                                                                        case NVC1C0_SET_SCG_CONTROL:
        return "NVC1C0_SET_SCG_CONTROL";
    case NVC1C0_INVALIDATE_CONSTANT_BUFFER_CACHE_A:
        return "NVC1C0_INVALIDATE_CONSTANT_BUFFER_CACHE_A";
                                            case NVC1C0_SET_SHADER_SHARED_MEMORY_WINDOW_A:
        return "NVC1C0_SET_SHADER_SHARED_MEMORY_WINDOW_A";
    case NVC1C0_SET_SHADER_SHARED_MEMORY_WINDOW_B:
        return "NVC1C0_SET_SHADER_SHARED_MEMORY_WINDOW_B";
    case NVC1C0_SCG_HYSTERESIS_CONTROL:
        return "NVC1C0_SCG_HYSTERESIS_CONTROL";
                                                case NVC1C0_SET_INLINE_QMD_ADDRESS_A:
        return "NVC1C0_SET_INLINE_QMD_ADDRESS_A";
    case NVC1C0_SET_INLINE_QMD_ADDRESS_B:
        return "NVC1C0_SET_INLINE_QMD_ADDRESS_B";
    case NVC1C0_LOAD_INLINE_QMD_DATA(0):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(0)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(1):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(1)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(2):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(2)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(3):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(3)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(4):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(4)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(5):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(5)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(6):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(6)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(7):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(7)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(8):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(8)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(9):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(9)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(10):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(10)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(11):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(11)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(12):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(12)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(13):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(13)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(14):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(14)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(15):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(15)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(16):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(16)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(17):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(17)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(18):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(18)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(19):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(19)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(20):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(20)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(21):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(21)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(22):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(22)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(23):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(23)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(24):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(24)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(25):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(25)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(26):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(26)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(27):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(27)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(28):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(28)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(29):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(29)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(30):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(30)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(31):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(31)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(32):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(32)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(33):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(33)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(34):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(34)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(35):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(35)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(36):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(36)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(37):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(37)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(38):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(38)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(39):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(39)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(40):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(40)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(41):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(41)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(42):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(42)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(43):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(43)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(44):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(44)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(45):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(45)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(46):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(46)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(47):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(47)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(48):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(48)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(49):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(49)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(50):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(50)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(51):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(51)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(52):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(52)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(53):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(53)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(54):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(54)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(55):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(55)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(56):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(56)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(57):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(57)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(58):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(58)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(59):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(59)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(60):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(60)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(61):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(61)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(62):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(62)";
    case NVC1C0_LOAD_INLINE_QMD_DATA(63):
        return "NVC1C0_LOAD_INLINE_QMD_DATA(63)";
                                                                                                                                        case NVC1C0_SET_SHADER_LOCAL_MEMORY_A:
        return "NVC1C0_SET_SHADER_LOCAL_MEMORY_A";
        case NVC1C0_SET_SHADER_LOCAL_MEMORY_WINDOW_A:
        return "NVC1C0_SET_SHADER_LOCAL_MEMORY_WINDOW_A";
    case NVC1C0_SET_SHADER_LOCAL_MEMORY_WINDOW_B:
        return "NVC1C0_SET_SHADER_LOCAL_MEMORY_WINDOW_B";
                                                                                                                            case NVC1C0_SET_TEX_SAMPLER_POOL_A:
        return "NVC1C0_SET_TEX_SAMPLER_POOL_A";
            case NVC1C0_SET_TEX_HEADER_POOL_A:
        return "NVC1C0_SET_TEX_HEADER_POOL_A";
            case NVC1C0_SET_PROGRAM_REGION_A:
        return "NVC1C0_SET_PROGRAM_REGION_A";
                                                                                            case NVC1C0_SET_SHADER_PERFORMANCE_COUNTER_SCTL_FILTER:
        return "NVC1C0_SET_SHADER_PERFORMANCE_COUNTER_SCTL_FILTER";
    case NVC1C0_SET_SHADER_PERFORMANCE_COUNTER_CORE_MIO_FILTER:
        return "NVC1C0_SET_SHADER_PERFORMANCE_COUNTER_CORE_MIO_FILTER";
    
    }
}

void
P_DUMP_NVC1C0_MTHD_DATA(FILE *fp, uint16_t idx, uint32_t data,
                         const char *prefix)
{
    UNUSED uint32_t parsed;
    switch (idx) {

  
    default:

    P_DUMP_NVB1C0_MTHD_DATA(fp, idx, data, prefix);
    break;

                                                  
    case NVC1C0_FE_ATOMIC_SEQUENCE_BEGIN:

    
        parsed = data;
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_FE_ATOMIC_SEQUENCE_END:

    
        parsed = data;
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                  
    case NVC1C0_OFFSET_OUT_UPPER:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.VALUE = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                              
    case NVC1C0_SET_DST_ORIGIN_BYTES_X:

    
        parsed = (data >> 0) & ((1u << 21) - 1);
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_SET_DST_ORIGIN_SAMPLES_Y:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                                      
    case NVC1C0_SET_SCG_CONTROL:

    
        parsed = (data >> 0) & ((1u << 9) - 1);
        fprintf(fp, "%s.COMPUTE1_MAX_SM_COUNT = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
    
        parsed = (data >> 12) & ((1u << 9) - 1);
        fprintf(fp, "%s.COMPUTE1_MIN_SM_COUNT = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
    
        parsed = (data >> 24) & ((1u << 1) - 1);
        fprintf(fp, "%s.DISABLE_COMPUTE1_LIMIT_IN_ALL_COMPUTE = ", prefix);
        switch (parsed) {
        case NVC1C0_SET_SCG_CONTROL_DISABLE_COMPUTE1_LIMIT_IN_ALL_COMPUTE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC1C0_SET_SCG_CONTROL_DISABLE_COMPUTE1_LIMIT_IN_ALL_COMPUTE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
        break;
  
    case NVC1C0_INVALIDATE_CONSTANT_BUFFER_CACHE_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.ADDRESS_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                          
    case NVC1C0_SET_SHADER_SHARED_MEMORY_WINDOW_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.BASE_ADDRESS_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_SET_SHADER_SHARED_MEMORY_WINDOW_B:

    
        parsed = data;
        fprintf(fp, "%s.BASE_ADDRESS = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_SCG_HYSTERESIS_CONTROL:

    
        parsed = (data >> 0) & ((1u << 1) - 1);
        fprintf(fp, "%s.USE_TIMEOUT_ONCE = ", prefix);
        switch (parsed) {
        case NVC1C0_SCG_HYSTERESIS_CONTROL_USE_TIMEOUT_ONCE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC1C0_SCG_HYSTERESIS_CONTROL_USE_TIMEOUT_ONCE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
    
        parsed = (data >> 1) & ((1u << 1) - 1);
        fprintf(fp, "%s.USE_NULL_TIMEOUT_ONCE = ", prefix);
        switch (parsed) {
        case NVC1C0_SCG_HYSTERESIS_CONTROL_USE_NULL_TIMEOUT_ONCE_FALSE:
            fprintf(fp, "FALSE\n");
            break;
        case NVC1C0_SCG_HYSTERESIS_CONTROL_USE_NULL_TIMEOUT_ONCE_TRUE:
            fprintf(fp, "TRUE\n");
            break;
        default:
            fprintf(fp, "0x%x\n", parsed);
            break;
        }
        break;
                                              
    case NVC1C0_SET_INLINE_QMD_ADDRESS_A:

    
        parsed = data;
        fprintf(fp, "%s.QMD_ADDRESS_SHIFTED8_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_SET_INLINE_QMD_ADDRESS_B:

    
        parsed = data;
        fprintf(fp, "%s.QMD_ADDRESS_SHIFTED8_LOWER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_LOAD_INLINE_QMD_DATA(0):
    case NVC1C0_LOAD_INLINE_QMD_DATA(1):
    case NVC1C0_LOAD_INLINE_QMD_DATA(2):
    case NVC1C0_LOAD_INLINE_QMD_DATA(3):
    case NVC1C0_LOAD_INLINE_QMD_DATA(4):
    case NVC1C0_LOAD_INLINE_QMD_DATA(5):
    case NVC1C0_LOAD_INLINE_QMD_DATA(6):
    case NVC1C0_LOAD_INLINE_QMD_DATA(7):
    case NVC1C0_LOAD_INLINE_QMD_DATA(8):
    case NVC1C0_LOAD_INLINE_QMD_DATA(9):
    case NVC1C0_LOAD_INLINE_QMD_DATA(10):
    case NVC1C0_LOAD_INLINE_QMD_DATA(11):
    case NVC1C0_LOAD_INLINE_QMD_DATA(12):
    case NVC1C0_LOAD_INLINE_QMD_DATA(13):
    case NVC1C0_LOAD_INLINE_QMD_DATA(14):
    case NVC1C0_LOAD_INLINE_QMD_DATA(15):
    case NVC1C0_LOAD_INLINE_QMD_DATA(16):
    case NVC1C0_LOAD_INLINE_QMD_DATA(17):
    case NVC1C0_LOAD_INLINE_QMD_DATA(18):
    case NVC1C0_LOAD_INLINE_QMD_DATA(19):
    case NVC1C0_LOAD_INLINE_QMD_DATA(20):
    case NVC1C0_LOAD_INLINE_QMD_DATA(21):
    case NVC1C0_LOAD_INLINE_QMD_DATA(22):
    case NVC1C0_LOAD_INLINE_QMD_DATA(23):
    case NVC1C0_LOAD_INLINE_QMD_DATA(24):
    case NVC1C0_LOAD_INLINE_QMD_DATA(25):
    case NVC1C0_LOAD_INLINE_QMD_DATA(26):
    case NVC1C0_LOAD_INLINE_QMD_DATA(27):
    case NVC1C0_LOAD_INLINE_QMD_DATA(28):
    case NVC1C0_LOAD_INLINE_QMD_DATA(29):
    case NVC1C0_LOAD_INLINE_QMD_DATA(30):
    case NVC1C0_LOAD_INLINE_QMD_DATA(31):
    case NVC1C0_LOAD_INLINE_QMD_DATA(32):
    case NVC1C0_LOAD_INLINE_QMD_DATA(33):
    case NVC1C0_LOAD_INLINE_QMD_DATA(34):
    case NVC1C0_LOAD_INLINE_QMD_DATA(35):
    case NVC1C0_LOAD_INLINE_QMD_DATA(36):
    case NVC1C0_LOAD_INLINE_QMD_DATA(37):
    case NVC1C0_LOAD_INLINE_QMD_DATA(38):
    case NVC1C0_LOAD_INLINE_QMD_DATA(39):
    case NVC1C0_LOAD_INLINE_QMD_DATA(40):
    case NVC1C0_LOAD_INLINE_QMD_DATA(41):
    case NVC1C0_LOAD_INLINE_QMD_DATA(42):
    case NVC1C0_LOAD_INLINE_QMD_DATA(43):
    case NVC1C0_LOAD_INLINE_QMD_DATA(44):
    case NVC1C0_LOAD_INLINE_QMD_DATA(45):
    case NVC1C0_LOAD_INLINE_QMD_DATA(46):
    case NVC1C0_LOAD_INLINE_QMD_DATA(47):
    case NVC1C0_LOAD_INLINE_QMD_DATA(48):
    case NVC1C0_LOAD_INLINE_QMD_DATA(49):
    case NVC1C0_LOAD_INLINE_QMD_DATA(50):
    case NVC1C0_LOAD_INLINE_QMD_DATA(51):
    case NVC1C0_LOAD_INLINE_QMD_DATA(52):
    case NVC1C0_LOAD_INLINE_QMD_DATA(53):
    case NVC1C0_LOAD_INLINE_QMD_DATA(54):
    case NVC1C0_LOAD_INLINE_QMD_DATA(55):
    case NVC1C0_LOAD_INLINE_QMD_DATA(56):
    case NVC1C0_LOAD_INLINE_QMD_DATA(57):
    case NVC1C0_LOAD_INLINE_QMD_DATA(58):
    case NVC1C0_LOAD_INLINE_QMD_DATA(59):
    case NVC1C0_LOAD_INLINE_QMD_DATA(60):
    case NVC1C0_LOAD_INLINE_QMD_DATA(61):
    case NVC1C0_LOAD_INLINE_QMD_DATA(62):
    case NVC1C0_LOAD_INLINE_QMD_DATA(63):

    
        parsed = data;
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                                      
    case NVC1C0_SET_SHADER_LOCAL_MEMORY_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.ADDRESS_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
      
    case NVC1C0_SET_SHADER_LOCAL_MEMORY_WINDOW_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.BASE_ADDRESS_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_SET_SHADER_LOCAL_MEMORY_WINDOW_B:

    
        parsed = data;
        fprintf(fp, "%s.BASE_ADDRESS = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                                                          
    case NVC1C0_SET_TEX_SAMPLER_POOL_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.OFFSET_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
          
    case NVC1C0_SET_TEX_HEADER_POOL_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.OFFSET_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
          
    case NVC1C0_SET_PROGRAM_REGION_A:

    
        parsed = (data >> 0) & ((1u << 17) - 1);
        fprintf(fp, "%s.ADDRESS_UPPER = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
                                                                                          
    case NVC1C0_SET_SHADER_PERFORMANCE_COUNTER_SCTL_FILTER:

    
        parsed = data;
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
  
    case NVC1C0_SET_SHADER_PERFORMANCE_COUNTER_CORE_MIO_FILTER:

    
        parsed = data;
        fprintf(fp, "%s.V = ", prefix);
        fprintf(fp, "(0x%x)\n", parsed);
        break;
        }
}
