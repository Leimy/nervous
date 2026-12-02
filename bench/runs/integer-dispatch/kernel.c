/* Shared input for 7c and the GCC cross-compiler. The driver bounds n. */
long long
kernel(long long n)
{
	long long i, acc;

	acc = 0;
	for(i = 1; i <= n; i++)
		acc += (i*i) % 7;
	return acc;
}
