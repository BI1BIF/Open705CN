# Only the J owner build includes this relocatable module. All math and codec
# state is released with the module. No EEPROM, peripheral access or TX API.
VO := $(MODDIR)/ownvoice
VOME := $(VO)/mbe
VOPF := $(VO)/pffft
MOD_ownvoice_SRCS := $(VO)/voice.c $(VO)/frames.c \
  $(filter-out %_avx2.c,$(sort $(wildcard $(VOME)/src/ambe/*.c $(VOME)/src/core/*.c $(VOME)/src/ecc/*.c))) \
  $(VOME)/src/imbe/imbe7200x4400.c $(VOPF)/src/pffft.c $(VOPF)/src/pffft_common.c
MOD_ownvoice_CFLAGS := $(MOD_LDARCH) -O2 -ffreestanding -fbuiltin -mno-unaligned-access -fno-tree-loop-distribute-patterns -ffunction-sections -fdata-sections -fstack-usage -std=gnu11 -fno-math-errno \
  -fno-strict-aliasing -ffp-contract=off -DMBE_BUILDING=1 -D__thread= -DNDEBUG -DPFFFT_SIMD_DISABLE=1 -DPFFFT_STATIC_DEFINE \
  -I$(VOME)/include -I$(VOME)/src/internal -I$(VOME)/tools/quality -I$(VOME) -I$(VOPF)/include/pffft -I$(VO)
MOD_ownvoice_CFLAGS += -isystem $(C2DIR)/port/include -I$(C2DIR)/port -I$(C2DIR)/port/libm
MOD_ownvoice_SRCS += $(filter $(C2DIR)/port/libm/%,$(C2_SRCS))
MOD_ownvoice_SRCS += $(VO)/math_port.c $(sort $(wildcard $(VO)/musl/*.c))
MOD_ownvoice_FILEFLAGS = $(C2_FILEFLAGS) $(if $(findstring /ownvoice/,$<),-include $(VO)/own_math.h)
MOD_ownvoice_SRCS += $(VO)/windows.c
MOD_ownvoice_FILEFLAGS += $(if $(filter %/mbe_encoder.c,$<),-Dmbe_analysis_init_tables=owner_analysis_init)
MOD_ownvoice_SRCS += $(VO)/rf/nxdn/nxdn_frame.c $(VO)/rf/fec/conv.c
MOD_ownvoice_SRCS += $(VO)/rf/nxdn/nxdn_call.c $(VO)/rf/p25/p25_call.c $(VO)/rf/p25/p25_unit.c \
 $(addprefix $(VO)/rf/fec/,bch63.c golay.c gf64.c rs63.c hamming.c) $(VOME)/src/imbe/imbe7200x4400_enc.c
