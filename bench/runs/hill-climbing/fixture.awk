# E at bottom right, S at top left, every leftward step legal in reverse.
BEGIN {
	for(y=0; y<64; y++){
		for(x=0; x<64; x++){
			c = 97 + (x<25 ? x : 25)
			if(x==0 && y==0) c=83
			if(x==63 && y==63) c=69
			printf "%c", c
		}
		print ""
	}
}
