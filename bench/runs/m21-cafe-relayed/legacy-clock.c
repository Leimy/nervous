static vlong
ticknanoseconds(void)
{
	uvlong ticks, hz;
	hz = 0;
	ticks = fastticks(&hz);
	if(hz == 0 || ticks == ~(uvlong)0)
		sysfatal("cannot read monotonic ticks: %r");
	return (ticks/hz)*1000000000ULL + (ticks%hz)*1000000000ULL/hz;
}

