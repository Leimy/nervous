static NvInsn getshape[] = {
	{Otestarity, 0, 3, 49},
	{Ogetelem, 1, 0, 0},
	{Ogetelem, 2, 0, 1},
	{Ogetelem, 3, 0, 2},
	{Otestarity, 1, 3, 46},
	{Ogetelem, 4, 1, 0},
	{Ogetelem, 5, 1, 1},
	{Ogetelem, 6, 1, 2},
	{Oguard, 46},
	{Oistype, 7, 2, 0},
	{Otestatom, 7, -1, 20},
	{Oistype, 8, 3, 0},
	{Otestatom, 8, -1, 20},
	{Oloadk, 9, -1},
	{Otestge, 2, 9, 20},
	{Otestlt, 2, 4, 20},
	{Oloadk, 10, -1},
	{Otestge, 3, 10, 20},
	{Otestlt, 3, 5, 20},
	{Ojump, 21},
	{Ofail, -1},
	{Oguardend, },
	{Oistype, 11, 6, 5},
	{Otestatom, 11, -1, 30},
	{Omul, 13, 3, 4},
	{Oadd, 14, 13, 2},
	{Omove, 15, 6},
	{Omove, 16, 14},
	{Otuple, 17, 15, 2},
	{Otailcall, -1, 17}
};

static GridConst getshapeconst[] = {
	{10, 1, Katom, "true"},
	{12, 1, Katom, "true"},
	{13, 1, Kint, "0"},
	{16, 1, Kint, "0"},
	{20, 0, Katom, "match_fail"},
	{23, 1, Katom, "true"},
	{29, 0, Kfunc, "bytegrid.byte_at"}
};

static NvInsn byteshape[] = {
	{Otestarity, 0, 2, 11},
	{Ogetelem, 1, 0, 0},
	{Ogetelem, 2, 0, 1},
	{Obinbyteat, 3, 1, 2, 5},
	{Ojump, 6},
	{Ofail, -1},
	{Oloadk, 4, -1},
	{Omove, 5, 4},
	{Omove, 6, 3},
	{Otuple, 7, 5, 2},
	{Oreturn, 7}
};

static GridConst byteshapeconst[] = {
	{5, 0, Katom, "match_fail"},
	{6, 1, Katom, "ok"}
};
