# Invoked from main/firmware. No image, signature, or deploy target.
include Makefile
skip := font start imgdata mod_manifest bi bi_trust
objects := $(filter-out $(addprefix $(B)/,$(addsuffix .o,$(skip))),$(OBJS)) $(DGOBJS) $(DATV_OBJS) $(FDVOBJS)
.PHONY: cn-objects
cn-objects: boundary $(objects)
	$(CROSS)ar rcs $(B)/libopen705cn.a $(objects)
