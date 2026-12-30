/* Executed by the scheduler which will enter the acquired block. */
TEXT nvjitsync(SB), 1, $-4
	ISB	$15	/* SY */
	RETURN
