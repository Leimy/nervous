BEGIN {
    if(n != 64 && n != 128 && n != 256) exit 1
    for(y=0; y<n; y++){
        for(x=0; x<n; x++){
            c = 97 + (x<25 ? x : 25)
            if(x==0 && y==0) c=83
            if(x==n-1 && y==n-1) c=69
            printf "%c", c
        }
        print ""
    }
}
