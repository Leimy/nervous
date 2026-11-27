# Print the expected inclusive 20-candidate ranges and their prime counts.
BEGIN {
    for(lo=2; lo<=ARGV[1]; lo+=20){
        hi=lo+19
        if(hi>ARGV[1]) hi=ARGV[1]
        count=0
        for(k=lo; k<=hi; k++){
            for(d=2; d*d<=k && k%d!=0; d++);
            if(d*d>k) count++
        }
        print lo,hi,count
    }
    exit
}
