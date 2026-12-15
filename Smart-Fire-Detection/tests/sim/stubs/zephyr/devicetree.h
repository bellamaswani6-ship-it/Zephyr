#ifndef SIM_DT_H
#define SIM_DT_H
#define DT_NODELABEL(x) x
#define DT_PROP(a, b) DT_PROP_I(a, b)
#define DT_PROP_I(a, b) DT_PROP_##a##_##b
#define DT_PROP_rcc_clock_frequency 16000000UL
#define DT_PROP_rcc_ahb_prescaler 1UL
#define DT_PROP_rcc_apb1_prescaler 1UL
#define DT_PROP_rcc_apb2_prescaler 1UL
#endif
