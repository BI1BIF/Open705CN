// ATV-only. Fixed /21 for Y/C reference and /84 for IQW3 and IF.
`include "ic705_params.vh"
module scope_ddc #(
    parameter LUT_FILE = "nco_lut.hex"
) (
    input  wire               clk,
    input  wire               rst,
    input  wire               clr,         // decimation changed: restart the CIC10
    input  wire               ce,          // ADC sample valid
    input  wire signed [15:0] adc,
    input  wire [31:0]        inc,
    input  wire [8:0]         d,           // 1..P_SC2_DMAX; 0 = wide (6.4512 MS/s)
    output wire               dv,
    output wire signed [23:0] i_out,
    output wire signed [23:0] q_out,
    input wire [3:0] gain,output wire yv,output wire [7:0] y, output wire tv_ce,output wire signed [17:0] tv_i,tv_q
);
    wire signed [17:0] c, s;
    nco #(.LUT_FILE(LUT_FILE)) u_nco (.clk(clk), .rst(rst), .ce(ce), .inc(inc), .cos_o(c), .sin_o(s));
    reg signed [15:0] x1, x2, x3, x4, x5;
    always @(posedge clk) if (ce) begin x1 <= adc; x2 <= x1; x3 <= x2; x4 <= x3; x5 <= x4; end
    reg signed [33:0] mi, mq;
    reg               mv1, dvm;
    reg signed [17:0] di, dq;
    reg [2:0]         prime;
    always @(posedge clk) begin
        if (rst) begin prime <= 0; mv1 <= 1'b0; dvm <= 1'b0; end
        else begin
            mv1 <= 1'b0;
            if (ce) begin
                mi <= x5 * c;
                mq <= -(x5 * s);
                if (prime != 3'd5) prime <= prime + 1'b1;
                mv1 <= (prime == 3'd5);
            end
            dvm <= mv1;
            di <= (mi + 34'sd16384) >>> `P_MIX_SH;
            dq <= (mq + 34'sd16384) >>> `P_MIX_SH;
        end
    end
    wire               cdv;
    wire signed [17:0] ci, cq;
    cic_dec #(.R(`P_SC_R), .G(`P_SC_G)) u_ci (.clk(clk), .rst(rst), .ce(dvm), .din(di), .dv(cdv), .dout(ci));
    cic_dec #(.R(`P_SC_R), .G(`P_SC_G)) u_cq (.clk(clk), .rst(rst), .ce(dvm), .din(dq), .dv(),    .dout(cq));

    detail_y front(.clk(clk),.rst(rst),.ce(dvm),.di(di),.dq(dq),.gain(gain),.yv(yv),.y(y));
    assign tv_ce=cdv; assign tv_i=ci; assign tv_q=cq;

    // ATV-only: d=4. Exact impulse response (1+z^-1+z^-2+z^-3)^10.
    // 18-bit complex input, 31 positive taps totalling 2^20. Output is
    // round(y * 2^5 / 2^20), within [-4194304,4194272] before the link.
    // One simple dual-port RAM, two 18x18 multipliers, 84 clocks per output.
    function signed [17:0] tap(input [4:0] idx);
        case (idx)
            5'd0: tap = 18'sd1;
            5'd1: tap = 18'sd10;
            5'd2: tap = 18'sd55;
            5'd3: tap = 18'sd220;
            5'd4: tap = 18'sd705;
            5'd5: tap = 18'sd1902;
            5'd6: tap = 18'sd4455;
            5'd7: tap = 18'sd9240;
            5'd8: tap = 18'sd17205;
            5'd9: tap = 18'sd29050;
            5'd10: tap = 18'sd44803;
            5'd11: tap = 18'sd63460;
            5'd12: tap = 18'sd82885;
            5'd13: tap = 18'sd100110;
            5'd14: tap = 18'sd112035;
            5'd15: tap = 18'sd116304;
            5'd16: tap = 18'sd112035;
            5'd17: tap = 18'sd100110;
            5'd18: tap = 18'sd82885;
            5'd19: tap = 18'sd63460;
            5'd20: tap = 18'sd44803;
            5'd21: tap = 18'sd29050;
            5'd22: tap = 18'sd17205;
            5'd23: tap = 18'sd9240;
            5'd24: tap = 18'sd4455;
            5'd25: tap = 18'sd1902;
            5'd26: tap = 18'sd705;
            5'd27: tap = 18'sd220;
            5'd28: tap = 18'sd55;
            5'd29: tap = 18'sd10;
            5'd30: tap = 18'sd1;
            default: tap = 18'sd0;
        endcase
    endfunction
    (* ramstyle = "M9K, no_rw_check" *) reg [35:0] history [0:63];
    reg [5:0] wp, rp;
    reg [4:0] filled, valid_taps;
    reg [4:0] k;
    reg [35:0] pair_in;
    reg signed [17:0] hk;
    wire signed [17:0] xi = pair_in[35:18], xq = pair_in[17:0];
    reg signed [35:0] pi, pq;
    reg signed [37:0] ai, aq;
    reg run, v1, v2, first1, first2;
    reg [42:0] ready;
    reg signed [23:0] oi, oq;
    wire take = cdv && wp[1:0] == 2'd3;
    always @(posedge clk) begin
        if (cdv && !rst && !clr) history[wp] <= {ci,cq};
        pair_in <= history[rp];
    end
    always @(posedge clk) begin
        if (rst || clr) begin
            wp <= 0; rp <= 0; filled <= 0; valid_taps <= 0;
            k <= 0; run <= 0; v1 <= 0; v2 <= 0; ready[39:0] <= 0;
            ai <= 0; aq <= 0;
        end else begin
            ready[39:0] <= {ready[38:0],take};
            if (cdv) begin
                wp <= wp + 1'b1;
                if (filled != 5'd31) filled <= filled + 1'b1;
            end
            if (take) begin
                run <= 1; k <= 0; rp <= wp;
                valid_taps <= filled == 5'd31 ? 5'd31 : filled + 1'b1;
            end else if (run) begin
                rp <= rp - 1'b1;
                k <= k + 1'b1;
                if (k == 5'd30) run <= 0;
            end
            // Ignore stale RAM after a restart, including uninitialised words.
            v1 <= run && k < valid_taps;
            hk <= tap(k);
            first1 <= k == 0;
            v2 <= v1;
            first2 <= first1;
            pi <= xi * hk; pq <= xq * hk;
            if (v2) begin
                ai <= (first2 ? 38'sd16384 : ai) + {{2{pi[35]}},pi};
                aq <= (first2 ? 38'sd16384 : aq) + {{2{pq[35]}},pq};
            end
        end
        // Match cic_var's final two free-running rounding stages across clr.
        // Only data already complete in the old comb pipeline can drain.
        ready[41:40] <= ready[40:39];
        ready[42] <= ready[41] && !rst && !clr;
        if (ready[39]) begin
            oi <= {ai[37],ai[37:15]};
            oq <= {aq[37],aq[37:15]};
        end
    end
    assign i_out = oi;
    assign q_out = oq;
    assign dv = ready[42];
endmodule

// SPDX-License-Identifier: GPL-3.0-or-later
// Receive-only PAL luminance from scope_ddc's 64.512 MS/s complex mixer.
// A separate path keeps the old narrow colour reference and audio clocks.
`ifndef OPEN705_DETAIL_Y_V
`define OPEN705_DETAIL_Y_V
module detail_y(
    input wire clk,rst,ce,
    input wire signed [17:0] di,dq,
    input wire [3:0] gain,
    output reg yv, output reg [7:0] y
);
    wire signed [17:0] fi,fq;
    wire fv;
    detail_y_rail u_i(clk,rst,ce,di,fv,fi);
    detail_y_rail u_q(clk,rst,ce,dq,,fq);

    // Two digits per clock. An incoming vector can coincide with the
    // previous root's last pair. Keep the envelope unsigned throughout.
    reg [35:0] ii,qq,rad;
    reg [17:0] root;
    reg [19:0] rem;
    reg [3:0] left, g0,g1;
    reg sqv,rv;
    wire [19:0] a={rem[17:0],rad[35:34]};
    wire [19:0] b={root,2'b01};
    wire [20:0] d0={1'b0,a}-{1'b0,b};
    wire [17:0] r0={root[16:0],!d0[20]};
    wire [17:0] m0=d0[20]?a[17:0]:d0[17:0];
    wire [19:0] c={m0,rad[33:32]};
    wire [20:0] d1={1'b0,c}-{1'b0,r0,2'b01};
    wire [17:0] r1={r0[16:0],!d1[20]};
    reg [32:0] scaled;
    wire [32:0] rnd=scaled+33'd512;
    always @(posedge clk) begin
        if(rst)begin
            sqv<=0; rv<=0; left<=0; yv<=0; y<=0;
        end else begin
            sqv<=fv;
            if(fv)begin ii<=fi*fi; qq<=fq*fq; g0<=gain; end
            if(sqv)begin rad<=ii+qq; root<=0; rem<=0; left<=9; g1<=g0; end
            else if(left!=0)begin
                root<=r1; rem<=d1[20]?c:d1[19:0];
                rad<={rad[31:0],4'd0}; left<=left-1'b1;
            end
            rv<=left==1;
            if(left==1)scaled<={15'd0,r1}<<g1;
            yv<=rv;
            if(rv)y<=|rnd[32:18]?8'hff:rnd[17:10];
        end
    end
endmodule

module detail_y_rail(
    input wire clk,rst,ce, input wire signed [17:0] x,
    output reg valid, output reg signed [17:0] out
);
    // CIC3 /3 as the finite sum [1 3 6 7 6 3 1]. Only the delay line
    // advances on ce. A finite burst flushes, including the last vector.
    reg signed [17:0] x1,x2,x3,x4,x5,x6,s3,m3;
    reg signed [18:0] s0,s1,s2;
    reg signed [20:0] ma;
    reg signed [19:0] mb;
    reg signed [22:0] aa,bb;
    reg [1:0] div;
    reg t1,t2,t3;
    wire signed [22:0] raw=aa+bb+23'sd16;
    always @(posedge clk)begin
        if(rst)begin
            x1<=0; x2<=0; x3<=0; x4<=0; x5<=0; x6<=0;
            div<=0; t1<=0; t2<=0; t3<=0;
        end else begin
            t1<=ce && div==2; t2<=t1; t3<=t2;
            if(ce)begin
                x1<=x; x2<=x1; x3<=x2; x4<=x3; x5<=x4; x6<=x5;
                if(div==2)begin
                    div<=0; s0<=x+x6; s1<=x1+x5; s2<=x2+x4; s3<=x3;
                end
                else div<=div+1'b1;
            end
            ma<={{2{s1[18]}},s1}+{s2[18],s2,1'b0};
            mb<={s0[18],s0}-{{2{s3[17]}},s3}; m3<=s3;
            aa<={{2{ma[20]}},ma}+{ma[20],ma,1'b0};
            bb<={{3{mb[19]}},mb}+{{2{m3[17]}},m3,3'd0};
        end
    end

    // 21.504 MHz, 36 symmetric taps. The passband includes moderate
    // VSB compensation, with transmission zeros at the PAL pilot and
    // D/K audio carrier. Q16 gain also matches the old CIC5 /21 scale.
    function signed [17:0] h0;
        input [3:0] k;
        begin case(k)
        0:h0=-1149; 1:h0=517; 2:h0=247; 3:h0=2300; 4:h0=1065;
        5:h0=155; 6:h0=-2212; 7:h0=-2077; default:h0=-263;
        endcase end
    endfunction
    function signed [17:0] h1;
        input [3:0] k;
        begin case(k)
        0:h1=3248; 1:h1=3650; 2:h1=-264; 3:h1=-7472; 4:h1=-11920;
        5:h1=-8436; 6:h1=4724; 7:h1=21846; default:h1=33859;
        endcase end
    endfunction
    reg signed [17:0] f0,f1;
    reg [1:0] cnt;
    reg [3:0] k;
    (* altera_attribute = "-name AUTO_SHIFT_REGISTER_RECOGNITION OFF" *)
    reg signed [17:0] z [0:35];
    reg signed [17:0] xa,xb,xc,xd,ha,hb,hc,hd;
    reg signed [35:0] pa,pb,pc,pd;
    reg signed [36:0] ab,cd;
    reg signed [37:0] term;
    reg signed [39:0] acc;
    wire signed [39:0] rounded=acc+40'sd32768;
    reg [3:0] first;
    reg [4:0] last;
    integer j;
    always @(posedge clk)begin
        if(rst)begin
            cnt<=0; k<=9; first<=0; last<=0; valid<=0; out<=0;
            for(j=0;j<36;j=j+1)z[j]<=0;
        end else begin
            if(k<9)k<=k+1'b1;
            if(t3)begin
                f0<=raw[22:5]; f1<=f0;
                if(cnt==2)begin
                    for(j=3;j<36;j=j+1)z[j]<=z[j-3];
                    z[0]<=raw[22:5]; z[1]<=f0; z[2]<=f1;
                    cnt<=0; k<=0;
                end else cnt<=cnt+1'b1;
            end
            first<={first[2:0],k==0}; last<={last[3:0],k==8};
            if(k<9)begin
                xa<=z[{2'b00,k}]; xb<=z[k+9]; xc<=z[k+18]; xd<=z[k+27];
                ha<=h0(k); hb<=h1(k); hc<=h1(8-k); hd<=h0(8-k);
            end
            pa<=xa*ha; pb<=xb*hb; pc<=xc*hc; pd<=xd*hd;
            ab<=pa+pb; cd<=pc+pd; term<=ab+cd;
            acc<=(first[3]?40'sd0:acc)+{{2{term[37]}},term};
            valid<=last[4];
            if(last[4])begin
                if(rounded>40'sd8589934591)out<=18'sh1ffff;
                else if(rounded< -40'sd8589934592)out<=18'sh20000;
                else out<=rounded[33:16];
            end
        end
    end
endmodule
`endif
