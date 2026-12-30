`include "ic705_params.vh"
module atv_luma(
 input wire yv,input wire [7:0] y,input wire snd, input wire [23:0] wa, input wire [7:0] wl8,
 input wire [1:0] color,input wire cs_v,input wire signed [19:0] cs_i,cs_q,
 input wire clk,rst,sv,ld,rs_v, input wire signed [23:0] rs_i,rs_q, input wire signed [17:0] si,sq, input wire [3:0] gain,
 output wire [31:0] al,ar,bl,br, output reg [15:0] slips
);
 wire rf_v;
 wire signed [23:0] rf_i,rf_q;
 fir_dec #(.NT(127),.D(16),.SH(16),.OW(24),.COEF_FILE("coef_atvrf.hex")) rf(
  .clk(clk),.rst(rst),.dv_in(rs_v),.i_in(rs_i>>>5),.q_in(rs_q>>>5),.dv_out(rf_v),.i_out(rf_i),.q_out(rf_q));
 function [7:0] rquant(input signed [23:0] v);
   reg signed [40:0] a;
   begin
    a=($signed({{17{v[23]}},v}) <<< gain)+41'sd512;
    a=a>>>10;
    rquant=a>127?8'h7f:a< -128?8'h80:a[7:0];
   end
 endfunction
 reg [15:0] rfword;
 always @(posedge clk) if(rst)rfword<=0;else if(rf_v)rfword<={rquant(rf_q),rquant(rf_i)};
 // Receive-only PAL. Preserve weak back-porch burst at the same Y gain.
 // One unit is 1/4 of the old chroma step. 0,1,2,3,5,8,13,21
 // use a signed 4-bit code with symmetric clipping and no DC bias.
 function [3:0] cquant(input signed [19:0] v);
  reg [19:0] mag;
  reg [34:0] q;
  reg [3:0] a;
  begin
   mag=v[19]? (~v + 20'd1) : v;
   q={15'b0,mag} << gain;
   a=q>=14333?7:q>=8853?6:q>=5480?5:q>=3373?4:q>=2108?3:q>=1265?2:q>=422?1:0;
   cquant=v[19]? (~a + 4'd1) : a;
  end
 endfunction
 // ATV-only link. Every 1008 clocks produce 112 live Y and 6 IQ.
 // Each independent restart block is 288 bits of Y + 48 bits of IQ.
 // A pair of 6- and 5-level errors fits into one 5-bit symbol.
 reg [5:0] pre;
 wire mark=pre==32,valid=pre==33;
 // WFM /8 = 48 ksps. Full scale is +/-75 kHz deviation; clip on larger offsets.
 // One LSB per sample carries the MSB-first 0xAA55 + level byte every 24 frames.
 reg [4:0] bp;
 reg [22:0] bits;
 always @(posedge clk) begin
   if(rst || !valid || !snd) begin bp<=0; bits<=0; end
   else if(ld) begin
     bp<=bp==23 ? 0 : bp+1'b1;
     bits<=bp==0 ? {15'h2A55,wl8} : {bits[21:0],1'b0};
   end
 end
 wire [6:0] pcm = wa[23]==wa[22] ? wa[22:16] : {wa[23],{6{!wa[23]}}};
 wire [7:0] a8={pcm,(bp==0)||bits[22]};
 reg [7:0] pred,base;
 reg [2:0] oddcode;
 reg [279:0] codes;
 reg [47:0] uv;
 reg [2:0] uvn;
 reg [6:0] ny;
 wire signed [9:0] e=$signed({2'b0,y})-$signed({2'b0,pred});
 wire [2:0] c1=e< -12?0:e< -3?1:e<0?2:e<4?3:e<13?4:5;
 wire [2:0] c2=e< -11?0:e< -2?1:e<3?2:e<12?3:4;
 wire signed [9:0] d1=c1==0?-19:c1==1?-5:c1==2?-1:c1==3?1:c1==4?5:19;
 wire signed [9:0] d2=c2==0?-19:c2==1?-4:c2==2?0:c2==3?4:19;
 wire signed [9:0] next_pred=$signed({2'b0,pred})+(ny[0]?d1:d2);
 wire [4:0] pair_w={oddcode,2'b0}+oddcode+c2;
 wire [4:0] tail=e< -16?5'd16:e>15?5'd15:e[4:0];

 // Compare the strongest 125us plateaus in two independent windows.
 // In 48kHz slots one PAL field is 960. A 525 field is 800.8 (or 800);
 // 962 slots can contain two peaks, so also recognise twice that period.
 // Re-evaluate between every pair of records, including a live retune.
 reg [15:0] energy;
 reg [15:0] h1,h2,h3,h4,h5;
 reg [18:0] best;
 wire [18:0] strength={3'd0,energy}+h1+h2+h3+h4+h5;
 reg [12:0] age,goal;
 reg init;
 wire first=init?(age>=6 && age<968):(age>=1430 && age<2390);
 wire second=init?(age>=978 && age<1940):(age>=2400 && age<3360);
 wire split=age==(init?13'd968:13'd2390);
 wire decide=age==(init?13'd1940:13'd3360);
 reg [12:0] peak1,peak2;
 wire [12:0] separation=peak2-peak1;
 reg fast;
 reg [12:0] est,next_start;
 wire [12:0] period=fast?13'd801:13'd960;
 wire [12:0] earliest=init?13'd1944:13'd3836;
 // Even a peak on the last window slot has 1344 clocks to settle.
 always @(posedge clk) begin
   fast<=(separation>=13'd784 && separation<=13'd818) ||
         (separation>=13'd1584 && separation<=13'd1620);
   est<=peak2+(fast?13'd795:13'd954);
   next_start<=est<earliest?est+period:est;
 end
 wire start=valid && ld && age==goal;
 always @(posedge clk) begin
   if(rst)begin pre<=0;energy<=0;h1<=0;h2<=0;h3<=0;h4<=0;h5<=0;
     age<=0;init<=1;goal<=2880;best<=0;peak1<=0;peak2<=0;
   end else begin
     if(yv)energy<=energy+y;
     if(ld) begin
       h1<=energy;h2<=h1;h3<=h2;h4<=h3;h5<=h4;energy<=yv?{8'd0,y}:0;
       if(!valid)pre<=pre+1'b1;
       if(valid)begin
         age<=age+1'b1;
         if(split)best<=0;
         if(first && strength>best)begin best<=strength;peak1<=age;end
         if(second && strength>best)begin best<=strength;peak2<=age;end
         // An empty window leaves the safe free-running goal in place.
         // With any input including noise and a format switch, never
         // overwrite the 3834-packet transmission in progress.
         if(decide && best!=0 && next_start>=earliest)goal<=next_start;
         if(start)begin age<=1;goal<=3840;best<=0;init<=0;end
       end
     end
   end
 end

 // The receiver reads a record while the formatter accumulates the next.
 // 1278 records = 19.96875ms. 3834 packet times leave 6 for phase tracking.
 reg [10:0] blocks;
 reg [9:0] wp,rp;
 reg [335:0] fifo[0:1023];
 reg [335:0] rd;
 reg [11:0] outnum;
 reg [1:0] lane;
 reg launch;
 wire recording=blocks<1278;
 wire finish=recording && yv && ny==111;
 wire fresh_uv=cs_v && uvn<6;
 wire [47:0] uv_next=fresh_uv?{cquant(cs_q),cquant(cs_i),uv[47:8]}:uv;
 always @(posedge clk)begin
   if(finish)fifo[wp]<={uv_next,tail,codes[279:5],base};
   rd<=fifo[rp];
 end
 // Count chroma in the same 1008-clock windows as Y, independent of
 // the relative phase of yv and cs_v. Store once at the block boundary.
 always @(posedge clk)begin
   if(rst)begin
     blocks<=1278;wp<=0;rp<=0;ny<=0;uvn<=0;outnum<=3834;lane<=0;
     pred<=0;oddcode<=0;base<=0;codes<=0;uv<=0;launch<=0;slips<=0;
   end else begin
     if(start)begin
       blocks<=0;wp<=0;rp<=0;ny<=0;uvn<=0;lane<=0;launch<=1;
       if(outnum<3833)slips<=slips+1'b1;
     end
     if(recording)begin
       if(cs_v)begin uv<=uv_next;uvn<=uvn+1'b1;end
       if(yv)begin
         if(ny==0)begin base<=y;pred<=y;end
         else begin
           pred<=next_pred[9]?8'd0:next_pred[8]?8'd255:next_pred[7:0];
           if(ny[0])oddcode<=c1;
           else codes<={pair_w,codes[279:5]};
         end
         ny<=ny+1'b1;
         if(ny==111)begin
           ny<=0;uvn<=0;wp<=wp+1'b1;blocks<=blocks+1'b1;
           if((uvn+cs_v)!=6 && blocks!=0)slips<=slips+1'b1;
         end
       end
     end
     if(ld && launch)begin outnum<=0;launch<=0;lane<=0;end
     else if(ld && outnum<3834)begin
       outnum<=outnum+1'b1;
       if(lane==2)begin lane<=0;rp<=rp+1'b1;end else lane<=lane+1'b1;
     end
   end
 end
 wire [95:0] lum=lane==0?rd[95:0]:lane==1?rd[191:96]:rd[287:192];
 wire [15:0] iq=lane==0?rd[303:288]:lane==1?rd[319:304]:rd[335:320];
 wire [7:0] tag=outnum==0?8'hfe:outnum>=3834?8'hff:{1'b0,outnum[6:0]};
 wire [7:0] aud=snd?a8:8'd0;
 wire [31:0] last=color?{aud,iq,tag}:{rfword,aud,tag};
 assign al=mark?(color?32'h705aa5d0:32'h705aa5e0):valid?lum[31:0]:0;
 assign ar=mark?~(color?32'h705aa5d0:32'h705aa5e0):valid?lum[63:32]:0;
 assign bl=mark?(color?32'h705aa5d1:32'h705aa5e1):valid?lum[95:64]:0;
 assign br=mark?~(color?32'h705aa5d1:32'h705aa5e1):valid?last:0;
endmodule
module tv_tune(input wire clk,tv,input wire [2:0] sid,input wire signed [5:0] tune,input wire [31:0] inc_sc,inc_rx,output wire [31:0] inc);
 // Constants rounded from P_HZ2INC_K. 6-bit signed fine tune in 2 kHz steps.
 reg [31:0] standard,offset,audio;
 reg signed [24:0] delta;
 always @(posedge clk) begin
   case(sid)
     3'd1:standard<=32'h11db6db7;
     3'd2:standard<=32'h15d34d35;
     3'd3:standard<=32'h17ced4ed;
     3'd4:standard<=32'h19cb2cb3;
     default:standard<=0;
   endcase
   delta<=tune*19'sh20821;
   offset<=standard+{{7{delta[24]}},delta};
   audio<=inc_sc+offset;
 end
 assign inc=(tv && sid!=0)?audio:inc_rx;
endmodule
