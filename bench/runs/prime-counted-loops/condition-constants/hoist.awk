/^func /{p=($2=="prime")} !p{print;next} /^func /{print;next} /^end$/{print;next}
{pc=$1+0; if(pc==4)print "4: loadk 4 1"; if(pc==9)next
 if(pc>=4 && pc<9)$1=(pc+1) ":"
 if($2=="mul" && pc==4)$3=7
 if($2=="testgt" && pc==5){$3=7;$5=9}
 if($2=="testeq" && pc==10)$4=4
 if($2=="recur" && pc==15){$3=5;$4=4}
 print}
