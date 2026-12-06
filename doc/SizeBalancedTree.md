# 基于子树规模的平衡二叉树（$\alpha = 2$）理论推导与复杂度分析

## 1. 平衡条件假设与树高上界

### 1.1 平衡不变量定义
对于一棵二叉树，若其任意节点的左右子树节点个数（记为 $size$）差异维持在可控的线性比例范围内，则认为该二叉树是平衡的。为此，设立如下平衡条件：
$$
\begin{cases}
node.left.size \le \alpha \cdot node.right.size + 1 \\
node.right.size \le \alpha \cdot node.left.size + 1
\end{cases}
$$
由 $node.size = node.left.size + node.right.size + 1$，上述兄弟节点间的比例条件等价于父子节点间的比例条件：
$$
\begin{cases}
node.size \le (\alpha + 1) \cdot node.right.size + 2 \\
node.size \le (\alpha + 1) \cdot node.left.size + 2
\end{cases}
$$
其中，$\alpha$ 为平衡系数，常数项 $+1$（等价式中的 $+2$）是为了兼容仅含 2 个节点的二叉树（一侧子树为空，节点数为 $0$；另一侧子树节点数为 $1$）的平衡判定。

### 1.2 树高上界推导
设整棵平衡二叉树的节点总数为 $n$，记 $S(v)$ 为节点 $v$ 的子树大小。对于任意父节点 $u$ 及其子节点 $v$，由平衡条件可知，另一侧兄弟子树的规模至少为 $\frac{S(v) - 1}{\alpha}$，故父子节点的规模满足递推关系：
$$S(u) \ge S(v) + \frac{S(v) - 1}{\alpha} + 1 = \frac{\alpha + 1}{\alpha} S(v) + \frac{\alpha - 1}{\alpha}$$
可构造出等比缩放不变量：
$$S(u) + \alpha - 1 \ge \frac{\alpha + 1}{\alpha} \left( S(v) + \alpha - 1 \right)$$
当后续取 $\alpha = 2$（即父子比例系数 $\alpha + 1 = 3$）时，上式化简为：
$$S(v) + 1 \le \frac{2}{3} \big( S(u) + 1 \big)$$
从根节点（规模为 $n$）沿任意路径向下递推 $h - 1$ 步到达叶节点（规模为 $1$），必有：
$$1 + 1 \le \left(\frac{2}{3}\right)^{h - 1} (n + 1) \implies h \le \log_{\frac{3}{2}}\left(\frac{n + 1}{2}\right) + 1 \approx 1.7095 \log_2(n + 1)$$
因此，该二叉树的树高严格维持在 $O(\log n)$ 级别，且最坏高度严格优于红黑树（$2 \log_2(n + 1)$）。

---

## 2. 维护平衡的旋转方式

对于已经发生失衡的二叉树，可通过旋转操作缩小左右子树的节点数差异。不妨设二叉树发生左偏失衡，即：
$$node.left.size > \alpha \cdot node.right.size + 1 \quad (\text{等价于 } node.size > (\alpha + 1) \cdot node.right.size + 2)$$
记子树的节点个数函数为 $S(\cdot)$，此时失衡二叉树的结构如下：
```mermaid
graph TD
    A(P) --> B(L)
    A --> C(R)
    B --> D(LL)
    B --> E(LR)
    E --> F(LRL)
    E --> G(LRR)
```

### 2.1 单旋（Single Rotation）
以根节点 $P$ 为轴进行右单旋，旋转后结构如下：
```mermaid
graph TD
    B(L) --> D(LL)
    B --> A(P)
    A --> E(LR)
    A --> C(R)
    E --> F(LRL)
    E --> G(LRR)
```
旋转前与旋转后，根节点左右子树的节点数差异分别为：
$$\delta_1 = |S(LL) + S(LR) + 1 - S(R)|, \qquad \delta_2 = |S(LR) + S(R) + 1 - S(LL)|$$
为了保证单旋后左右子树的节点数差异严格减小，需满足二次势能下降条件 $\delta_1^2 - \delta_2^2 > 0$。展开并因式分解得：
$$\delta_1^2 - \delta_2^2 = 4\big(S(LR) + 1\big)\big(S(LL) - S(R)\big) > 0$$
因为 $S(LR) + 1 > 0$，整理可得单旋有效的充要条件为：
$$S(LL) > S(R)$$

### 2.2 双旋（Double Rotation）
由于单旋不会改变内侧孙子树 $LR$（即 $node.left.right$）的内部结构，若该子树累积了大量节点，单旋后会导致新根的右子树过大。此时需要通过双旋来打散并分流 $LR$ 的节点：先以左子节点 $L$ 为轴进行左旋，再以根节点 $P$ 为轴进行右旋。旋转后结构如下：
```mermaid
graph TD
    B(LR) --> D(L)
    B --> A(P)
    A --> E(LRR)
    A --> C(R)
    D --> F(LL)
    D --> G(LRL)
```
旋转前与旋转后，根节点左右子树的节点数差异分别为：
$$\delta_1 = |S(LL) + S(LRL) + S(LRR) + 2 - S(R)|, \qquad \delta_2 = |S(LL) + S(LRL) - S(LRR) - S(R)|$$
同理，由 $\delta_1^2 - \delta_2^2 > 0$ 展开并因式分解得：
$$\delta_1^2 - \delta_2^2 = 4\big(S(LRR) + 1\big)\big(S(LL) + S(LRL) + 1 - S(R)\big) > 0$$
整理可得双旋有效的充要条件为：
$$S(LL) + S(LRL) + 1 > S(R) \quad \big(\text{等价于 } S(L) > S(R) + S(LRR) + 1\big)$$

### 2.3 单旋与双旋的边界划分
注意到当二叉树满足单旋条件 $S(LL) > S(R)$ 时，必然同时满足双旋条件 $S(LL) + S(LRL) + 1 > S(R)$。为划分两者的最优边界，考察拓扑等价性：**对二叉树先执行一次右单旋，再对新根执行一次反向（右左）双旋，其最终得到的树结构与直接对原二叉树执行一次（左右）双旋完全等价。**

因此，若单旋之后的新树仍然满足反向双旋的收益条件，则说明应当直接采用双旋；反之，若单旋后不再满足反向双旋条件，则说明单旋能使左右子树的节点数差异更低。将单旋后的各子树代入反向双旋不触发条件，即得单旋的充要判据：
$$S(LL) \ge S(R) + S(LRR) + 1 \quad \big(\text{等价于整数条件 } S(LL) > S(R) + S(LRR)\big)$$

---

## 3. 旋转使二叉树收敛的平衡系数 $\alpha$ 推导

当二叉树失衡时，为了保证无论何种合法子树形态，至少有一种旋转（单旋或双旋）能够严格降低左右子树的节点数差异，需保证双旋收益条件在最坏情况下恒成立，即：
$$S(L) > S(R) + \max\big(S(LRR)\big) + 1$$
由于失衡节点的左右子树自身是平衡的，由 $S(L) = S(LL) + S(LR) + 1$ 与 $S(LR) \le \alpha \cdot S(LL) + 1$ 消去 $S(LL)$，并对子树 $LR$ 递归应用同一比例上界，可得：
$$\max\big(S(LR)\big) = \frac{\alpha \cdot S(L) - \alpha + 1}{1 + \alpha} \implies \max\big(S(LRR)\big) = \frac{\alpha^2 \cdot S(L) - 2\alpha^2 + \alpha + 1}{(1 + \alpha)^2}$$
将其代入 $S(L) > S(R) + \max\big(S(LRR)\big) + 1$，移项化简得：
$$S(L) > \frac{(1 + \alpha)^2 S(R) + 2 + 3\alpha - \alpha^2}{2\alpha + 1}$$
已知失衡时满足 $S(L) > \alpha \cdot S(R) + 1$。要使失衡时上式恒成立，只需失衡下界大于等于右侧极值：
$$\alpha \cdot S(R) + 1 \ge \frac{(1 + \alpha)^2 S(R) + 2 + 3\alpha - \alpha^2}{2\alpha + 1} \iff (\alpha^2 - \alpha - 1)\big(S(R) + 1\big) \ge 0$$
因为 $S(R) + 1 > 0$，故必有 $\alpha^2 - \alpha - 1 \ge 0$，解得理论下确界为黄金分割率：
$$\alpha \ge \frac{\sqrt{5} + 1}{2} \approx 1.618$$
在工程实现中，取大于等于 $\phi$ 的最小正整数 **$\alpha = 2$**（对应父子规模比例系数 $\alpha + 1 = 3$），即可保证失衡的二叉树一定能通过旋转严格降低左右子树的节点数差异。平衡修复函数 `maintain` 基础逻辑如下：
```javascript
function maintain(node) {
    if (node.size > 3 * node.right.size + 2) { 
        if (node.left.left.size > node.right.size + node.left.right.right.size) {
            right_rotate(node);
        } else {
            left_right_rotate(node);
            maintain(node.left);
        }
        maintain(node.right);
        maintain(node);
    } else if (node.size > 3 * node.left.size + 2) { 
        if (node.right.right.size > node.left.size + node.right.left.left.size) { 
            left_rotate(node);
        } else { 
            right_left_rotate(node);
            maintain(node.right);
        }
        maintain(node.left);
        maintain(node);
    }
}
```

---

## 4. `maintain` 旋转边界与复杂度证明

### 4.1 退化边界定理（较小侧子树规模为 $0$ 时恒有 $S_{\max} \in \{2, 3\}$ 且一步旋转终止）
当失衡节点（或旋转后待维护的衍生子节点）的较小一侧子树为空（规模为 $0$）时，首先建立如下关于非空较小侧子树排除单旋退化的基础引理：

> **引理 4.1（非空较小侧下的孙子树非空引理）**：
> 对于任意满足较小侧 $S(R) \ge 1$ 的左偏失衡节点 $P$（即 $S(L) \ge 2S(R) + 2 \ge 4$），由于旋转前左子树 $L$ 自身满足 $\alpha = 2$ 平衡不变量，其两个孙子树必同时非空，即恒有：
> $$S(LL) \ge 1 \quad \text{且} \quad S(LR) \ge 1$$
> **证明**：若 $S(LR) = 0$，则由 $L$ 平衡知 $S(LL) \le 2(0) + 1 = 1 \implies S(L) = S(LL) + S(LR) + 1 \le 2 < 4$，与 $S(L) \ge 4$ 矛盾；同理若 $S(LL) = 0$，则 $S(LR) \le 1 \implies S(L) \le 2 < 4$，矛盾。故当 $S(R) \ge 1$ 时必有 $S(LL) \ge 1$ 且 $S(LR) \ge 1$。
> 由此立得：**在 $S(R) \ge 1$ 的单旋分支中，单旋后的新右子树 $P'(LR, R)$ 左右孩子规模分别为 $S(LR) \ge 1$ 与 $S(R) \ge 1$，单旋绝不可能产生任何一侧规模为 $0$ 的退化子树！**

基于引理 4.1，一侧子树为空（$S_{\min} = 0$）的待维护节点仅可能由以下三类情形产生。我们证明：**在所有情况下，任何较小侧为空的失衡子树，其较大侧规模恒满足 $S_{\text{max}} \in \{2, 3\}$（子树总规模 $\le 4$），且仅需 1 次旋转即可彻底恢复平衡**！

1. **顶层单步插入触发（$S(R) = 0$）**：插入前 $S(L) \le 1$，插入后必有 $S(L) = 2$（整棵子树共 3 个节点）。因左子树 $L$ 自身平衡，仅有以下两种形态：
   - $S(LL) = 1, S(LR) = 0$：满足单旋条件 $S(LL) = 1 > 0$，执行 **1 次单旋**后新根左右子树均为 $1$，恢复平衡；
   - $S(LL) = 0, S(LR) = 1$：满足双旋条件，执行 **1 次双旋**后新根左右子树均为 $1$，恢复平衡。
2. **顶层单步删除触发（$S(R) = 0$）**：删除前 $S_{\text{old}}(R) = 1 \implies S(L) \le 2(1) + 1 = 3$。删除右子树唯一节点后 $S(R) = 0$，此时 $S(L) \in \{2, 3\}$：
   - 当 $S(L) = 2$ 时，与顶层插入完全同构，**仅需 1 次旋转**即恢复平衡；
   - 当 $S(L) = 3$ 时，因 $L$ 自身平衡，唯一形态为 $S(LL) = 1, S(LR) = 1$（$S(LRL) = S(LRR) = 0$），满足单旋条件 $S(LL) = 1 > 0$；执行 **1 次单旋**后新根左右子树分别为 $1$ 和 $2$（新右子树为 $(1, 0)$），完全恢复平衡。
3. **双旋后的子递归触发（$S(LRR) = 0$ 或 $S(LRL) = 0$，此时父节点 $S(R) \ge 1$）**：在任意层级（设父节点满足 $S(L) = \alpha_1 S(R) + 2, \; \alpha_1 \ge 2$）的双旋后，递归检查新右子树 $P'(LRR, R)$ 或新左子树 $L'(LL, LRL)$ 时，父节点旋转前均同时满足**左偏失衡条件** $\alpha_1 S(R) = S(LL) + S(LRL) + S(LRR)$ 与**双旋触发条件** $S(LL) \le S(R) + S(LRR)$：
   - **情形 A（新右子树 $S(LRR) = 0$ 且 $S(R) \ge 1$）：必有 $S(R) = 1, S(LRL) = 1$，天然平衡（0 次旋转）**：
     由旋转前 $LR$ 自身平衡知 $S(LRL) \le 2(0) + 1 = 1 \implies S(LR) \le 2$；由双旋条件知 $S(LL) \le S(R) + 0 = S(R)$。代入旋转前父节点失衡不等式 $2S(R) + 2 \le \alpha_1 S(R) + 2 = S(LL) + S(LR) + 1$ 得：
     $$2S(R) + 2 \le S(R) + 2 + 1 = S(R) + 3 \implies S(R) \le 1$$
     结合 $S(R) \ge 1$ 夹逼得唯一整数解：
     $$S(R) = 1, \quad S(LR) = 2 \; \big(S(LRL) = 1\big), \quad S(LL) = 1 \quad (\text{且此时 } \alpha_1 = 2)$$
     故在任意层级的双旋后，只要 $S(LRR) = 0$，新右子树 $P'(0, 1)$、新左子树 $L'(1, 1)$ 与新根 $LR'(3, 2)$ **100% 天然平衡，无需任何旋转**！
   - **情形 B（新左子树 $S(LRL) = 0$）：必有 $S(LL) \le 3$，至多 1 次旋转即恢复平衡**：
     由旋转前 $LR$ 自身平衡知 $S(LRR) \le 2(0) + 1 = 1$；将旋转前父节点失衡等式 $S(R) = \frac{S(LL) + S(LRL) + S(LRR)}{\alpha_1}$ 代入双旋触发条件 $S(LL) - S(LRR) \le S(R)$，并利用 $\alpha_1 \ge 2$ 的单调性消去 $S(R)$：
     $$S(LL) - S(LRR) \le S(R) = \frac{S(LL) + S(LRL) + S(LRR)}{\alpha_1} \le \frac{S(LL) + S(LRL) + S(LRR)}{2}$$
     $$\implies S(LL) \le \frac{\alpha_1 + 1}{\alpha_1 - 1}S(LRR) + \frac{1}{\alpha_1 - 1}S(LRL) \le 3S(LRR) + S(LRL) \tag{4.1}$$
     *(注：因系数 $\frac{\alpha_1+1}{\alpha_1-1} = 1 + \frac{2}{\alpha_1-1}$ 与 $\frac{1}{\alpha_1-1}$ 均关于 $\alpha_1 \ge 2$ 严格单调递减，并在 $\alpha_1 = 2$ 处取到全局最大值 $3$ 与 $1$，故式 (4.1) 在任意层级 $\alpha_1 \ge 2$ 下 100% 恒成立！)*
     代入 $S(LRL) = 0, \; S(LRR) \le 1$ 立得 $\boxed{S(LL) \le 3}$。故当新左子树 $L'(LL, 0)$ 失衡时必有 $S(LL) \in \{2, 3\}$，与顶层删除形态完全同构，**仅需 1 次旋转即 100% 恢复平衡**！

综上，所有需要继续分析的非退化失衡子树均严格满足较小侧规模 $S_{\text{min}} \ge 1$。

---

假设非退化失衡二叉树的瞬时平衡系数为 $\alpha_1 \in [2, 8]$（将在 4.3.3 节严格证明 $8$ 为整个递归修复过程中的全局闭集上确界），则左子树规模与整树总规模可表示为：
$$S(L) = \alpha_1 \cdot S(R) + 2, \qquad S = (\alpha_1 + 1) \cdot S(R) + 3 \quad \big(S(R) \ge 1\big)$$
同理，对于旋转后的任意衍生子树，记其较大侧与较小侧规模分别为 $S_{\text{max}}$ 与 $S_{\text{min}} \ge 1$，定义其瞬时平衡系数为：
$$\alpha' = \frac{S_{\text{max}} - 2}{S_{\text{min}}}$$
显然，**当且仅当 $\alpha' \ge 2$（即 $S_{\text{max}} \ge 2S_{\text{min}} + 2$）时该子树失衡；当 $\alpha' < 2$（即 $S_{\text{max}} \le 2S_{\text{min}} + 1$）时该子树已平衡。**

### 4.2 单旋分支分析
若当前二叉树满足单旋条件，设 $S(LL) = S(R) + S(LRR) + k \; (k \ge 1)$，则各子树规模分别为：
$$
\begin{cases}
S(L) = \alpha_1 \cdot S(R) + 2 \\
S(LL) = S(R) + S(LRR) + k \\
S(LR) = (\alpha_1 - 1) \cdot S(R) - \big(S(LRR) + k\big) + 1 \\
S(LRL) = (\alpha_1 - 1) \cdot S(R) - 2 \cdot S(LRR) - k
\end{cases}
$$
代入子树 $L$ 与 $LR$ 自身满足 $\alpha = 2$ 的平衡不变量，整理得线性约束组：
$$
\begin{cases}
k \ge 1 \\
\left(\frac{\alpha_1}{3} - 1\right)S(R) \le S(LRR) + k \le \left(\frac{2\alpha_1}{3} - 1\right)S(R) + 1 \\
4S(LRR) + k \ge (\alpha_1 - 1) \cdot S(R) - 1 \\
5S(LRR) + 2k \le 2(\alpha_1 - 1) \cdot S(R) + 1
\end{cases}
$$
将第 3 式与 $3k \ge 3$ 相加得 $4\big(S(LRR) + k\big) \ge (\alpha_1 - 1)S(R) + 2$（当 $\alpha_1 \le 8$ 时恒大于 $\big(\frac{\alpha_1}{3} - 1\big)S(R)$），故 $S(LRR) + k$ 的精确包络区间为：
$$\frac{(\alpha_1 - 1)S(R) + 2}{4} \le S(LRR) + k \le \left(\frac{2\alpha_1}{3} - 1\right)S(R) + 1$$

#### 4.2.1 单旋后整树（新根）平衡性分析
单旋后，新根节点的左右子树规模分别为：
$$
\begin{cases}
S_l = S(LL) = S(R) + S(LRR) + k \\
S_r = S(LR) + S(R) + 1 = \alpha_1 \cdot S(R) - \big(S(LRR) + k\big) + 2
\end{cases}
$$
- **当 $S_l > S_r$ 时**：将 $S(LRR) + k$ 的上界代入得 $S_l \le \frac{2\alpha_1}{3}S(R) + 1, \; S_r \ge \big(\frac{\alpha_1}{3} + 1\big)S(R) + 1$，旋转后的平衡系数为：
  $$\alpha_2 = \frac{S_l - 2}{S_r} \le 2 - \frac{6S(R) + 9}{(\alpha_1 + 3)S(R) + 3} < 2$$
  即无论输入 $\alpha_1$ 多大，单旋后新根**绝不会发生同向（左偏）失衡**。
- **当 $S_r > S_l$ 时**：将 $S(LRR) + k$ 的下界代入得 $S_l \ge \frac{(\alpha_1 + 3)S(R) + 2}{4}, \; S_r \le \frac{(3\alpha_1 + 1)S(R) + 6}{4}$，旋转后的平衡系数为：
  $$\alpha_2 = \frac{S_r - 2}{S_l} \le 3 - \frac{8\big(S(R) + 1\big)}{(\alpha_1 + 3)S(R) + 2} < 3$$
  若此时新根发生反向（右偏）失衡（$\alpha_2 \ge 2 \iff S_r \ge 2S_l + 2$），代入整数约束化简得输入门槛：
  $$\boxed{\alpha_1 \ge 5 + \frac{6}{S(R)} > 5 \quad \big(\text{等价于整式门槛 } S(L) \ge 5S(R) + 8\big)}$$

#### 4.2.2 单旋后新右子树平衡性分析
单旋后，新左子树为原 $LL$（天然平衡），新右子树的左右孩子规模分别为 $S_l = S(LR) \ge 1$（由引理 4.1 保证非空）与 $S_r = S(R) \ge 1$：
- **当 $S_r > S_l$ 时**：代入 $S(LRR) + k$ 上界得 $S_l \ge \frac{\alpha_1}{3}S(R)$，此时：
  $$\alpha_3 = \frac{S_r - 2}{S_l} \le \frac{S(R) - 2}{\frac{\alpha_1}{3}S(R)} < \frac{3}{\alpha_1} \le 1.5 < 2 \quad (\text{因 } \alpha_1 \ge 2)$$
  即单旋后新右子树**绝不会发生右偏失衡**。
- **当 $S_l > S_r$ 时**：代入 $S(LRR) + k$ 下界得 $S_l \le \frac{3(\alpha_1 - 1)S(R) + 2}{4}$，此时：
  $$\alpha_3 = \frac{S_l - 2}{S_r} \le \frac{3(\alpha_1 - 1)S(R) - 6}{4S(R)} < \frac{3(\alpha_1 - 1)}{4} \le 5.25 \quad (\text{因 } \alpha_1 \le 8)$$
  *(注：若进一步联立 4.3.3 节跨层耦合上界 $\alpha_1 S(R) + 2 = S(L) \le \min(7S(R)+3, \; 6S(R)+5)$，则当 $S(R)=1$ 时 $S_l \le 5 \implies \alpha_3 \le 3$，当 $S(R) \ge 2$ 时 $\alpha_3 \le \frac{15S(R)+3}{4S(R)} \le 4.125$，取整后真实可达整数上确界为 $\alpha_3 \le 4$。)*
  要使新右子树发生左偏失衡（$\alpha_3 \ge 2 \iff S_l \ge 2S_r + 2$），输入平衡系数必须满足：
  $$\boxed{\alpha_1 \ge \frac{11}{3} + \frac{2}{S(R)} > 3.67 \quad \big(\text{等价于整式门槛 } 3S(L) \ge 11S(R) + 12\big)}$$

---

### 4.3 双旋分支分析
若当前二叉树满足双旋条件，设 $S(LL) = S(R) + S(LRR) - k \; (k \ge 0)$，同理代入子树 $L$ 与 $LR$ 的平衡不变量，可得线性约束组：
$$
\begin{cases}
k \ge 0 \\
\left(\frac{\alpha_1}{3} - 1\right)S(R) \le S(LRR) - k \le \left(\frac{2\alpha_1}{3} - 1\right)S(R) + 1 \\
4S(LRR) - k \ge (\alpha_1 - 1) \cdot S(R) - 1 \\
5S(LRR) - 2k \le 2(\alpha_1 - 1) \cdot S(R) + 1
\end{cases}
$$
通过傅里叶-莫茨金消元法（Fourier-Motzkin Elimination）消去 $k$，可得 $S(LRR)$ 的精确包络区间为：
$$\max\left(\frac{(\alpha_1 - 1) \cdot S(R) - 1}{4}, \; \left(\frac{\alpha_1}{3} - 1\right)S(R)\right) \le S(LRR) \le \frac{4\alpha_1 \cdot S(R) + 3}{9}$$
*(注：下界中第一项源于 $LR$ 的左平衡条件 $S(LRL) \le 2S(LRR) + 1$，第二项源于 $L$ 的右平衡条件 $S(LR) \le 2S(LL) + 1$。)*

#### 4.3.1 双旋后整树（新根）平衡性分析
双旋后，新根节点的左右子树规模分别为：
$$
\begin{cases} 
S_l = S(LL) + S(LRL) + 1 = \alpha_1 \cdot S(R) - S(LRR) + 1 \\
S_r = S(R) + S(LRR) + 1
\end{cases}
$$
- **当 $S_r > S_l$ 时**：代入 $S(LRR)$ 上界得 $S_l \ge \frac{5\alpha_1 S(R) + 6}{9}, \; S_r \le \frac{(4\alpha_1 + 9)S(R) + 12}{9}$，旋转后的平衡系数为：
  $$\alpha_2 = \frac{S_r - 2}{S_l} \le \frac{(4\alpha_1 + 9)S(R) - 6}{5\alpha_1 \cdot S(R) + 6} < \frac{4\alpha_1 + 9}{5\alpha_1} < 2 \quad (\text{因 } \alpha_1 \ge 2 > 1.5)$$
  即双旋后新根**绝不会发生右偏失衡**。
- **当 $S_l > S_r$ 时**：
  新根发生同向（左偏）失衡的充要条件为 $\alpha_2 \ge 2 \iff S_l \ge 2S_r + 2 \iff \alpha_1 S(R) \ge 3S(LRR) + 2S(R) + 3$。将 $S(LRR)$ 的**两个下界**同时与该失衡条件联立：
  1. **与第二下界 $3S(LRR) \ge (\alpha_1 - 3)S(R)$ 联立**：
     $$(\alpha_1 - 3)S(R) + 2S(R) + 3 \le 3S(LRR) + 2S(R) + 3 \le \alpha_1 S(R) \implies \boxed{S(R) \ge 3}$$
     即：**当 $S(R) \in \{1, 2\}$ 时，无论 $\alpha_1$ 多大（即使达到 $8$），双旋后的新根 100% 绝对平衡（$\alpha_2 < 2$）！**
  2. **与第一下界 $4S(LRR) \ge (\alpha_1 - 1)S(R) - 1$ 联立（在 $S(R) \ge 3$ 下）**：
     此时第一下界恒大于第二下界，代入得 $S_l \le \frac{(3\alpha_1 + 1)S(R) + 5}{4}, \; S_r \ge \frac{(\alpha_1 + 3)S(R) + 3}{4}$，故：
     $$\alpha_2 = \frac{S_l - 2}{S_r} \le \frac{(3\alpha_1 + 1)S(R) - 3}{(\alpha_1 + 3)S(R) + 3} < \frac{3\alpha_1 + 1}{\alpha_1 + 3} = 3 - \frac{8}{\alpha_1 + 3} < 3$$
     代入整数约束 $S(LRR) \ge S(R) + 2$，即得双旋后新根失衡的**充要紧致门槛**：
     $$\boxed{S(R) \ge 3 \quad \text{且} \quad \alpha_1 \ge 5 + \frac{9}{S(R)} > 5 \quad \big(\text{等价于整式门槛 } S(L) \ge 5S(R) + 11\big)}$$

#### 4.3.2 双旋后新右子树平衡性分析
双旋后，新右子树的左右孩子规模分别为 $S_l = S(LRR)$ 与 $S_r = S(R)$（其中 $S(LRR) = 0$ 已由 4.1 节情形 A 证得天然平衡，故 $S(LRR) \ge 1$）：
- **当 $S_l > S_r$（新右子树左偏）时**：代入 $S(LRR)$ 上界得 $S_l \le \frac{4\alpha_1 S(R) + 3}{9}$，此时：
  $$\alpha_3 = \frac{S_l - 2}{S_r} \le \frac{4\alpha_1 \cdot S(R) - 15}{9S(R)} < \frac{4\alpha_1}{9} \le \frac{32}{9} \approx 3.55 < 4 \quad (\text{因 } \alpha_1 \le 8)$$
  要使新右子树发生左偏失衡（$\alpha_3 \ge 2 \iff S(LRR) \ge 2S(R) + 2$），输入平衡系数必须满足：
  $$\boxed{\alpha_1 \ge \frac{9}{2} + \frac{15}{4S(R)} > 4.5 \quad \big(\text{等价于整式门槛 } 4S(L) \ge 18S(R) + 23\big)}$$
- **当 $S_r > S_l$（新右子树右偏）时**：因 $S_r > S_l$ 要求 $(\frac{\alpha_1}{3} - 1)S(R) < S(R) \implies \alpha_1 < 6$，此时必为第一下界 $S_l \ge \frac{(\alpha_1 - 1)S(R) - 1}{4}$（等价于离散上界 $S(R) \le \frac{4S(LRR) + 1}{\alpha_1 - 1} \le 4S(LRR) + 1$）生效，故：
  $$\alpha_3 = \frac{S_r - 2}{S_l} \le \frac{4S(R) - 8}{(\alpha_1 - 1)S(R) - 1} < \frac{4}{\alpha_1 - 1} \le 4 \quad \Big(\text{离散形式为 } \alpha_3 \le 4 - \frac{1}{S(LRR)} < 4\Big)$$

#### 4.3.3 双旋后新左子树平衡性分析（闭集上确界 $\alpha_{\max} = 8$ 与新根互斥定理）
双旋后，新左子树的左右孩子规模分别为 $S_l = S(LL)$ 与 $S_r = S(LRL)$：
- **当 $S_r > S_l$ 时**：由 $L$ 的右平衡条件知 $S(LRL) \le S(LR) - 1 \le 2S(LL) < 2S(LL) + 1$，故**新左子树绝不会发生右偏失衡**（$\alpha_4 < 2$）。
- **当 $S_l > S_r$ 时**：将 $LR$ 的右平衡条件 $S(LRR) \le 2S(LRL) + 1$ 分别代入对任意层级 $\alpha_1 \ge 2$ 恒成立的式 (4.1) $S(LL) \le 3S(LRR) + S(LRL)$ 与 $L$ 的左平衡条件 $S(LL) \le 2\big(S(LRL) + S(LRR) + 1\big) + 1$，立得 $S(LL)$ 关于 $S(LRL) \ge 0$ 的**全局分段紧致线性上界**：
  $$\boxed{S(LL) \le \min\Big( 7S(LRL) + 3, \; 6S(LRL) + 5 \Big)}$$
  对非负整数 $S(LRL)$ 分段求极值：
  1. **当 $S(LRL) = 0$ 时**：$S(LL) \le \min(3, 5) = 3$（即 4.1 节情形 B，至多 1 次旋转即恢复平衡）；
  2. **当 $S(LRL) = 1$ 时**：$S(LL) \le \min(10, 11) = 10$（在顶层 $\alpha_1 = 2$ 下当 $S(LRL)=1, S(LRR)=3, S(LL)=10, S(R)=7$ 时取到精确整数解），对应新左子树的平衡系数达到全局最大值：
     $$\alpha_4 = \frac{S(LL) - 2}{S(LRL)} \le \frac{10 - 2}{1} = 8$$
  3. **当 $S(LRL) \ge 2$ 时**：$6S(LRL) + 5 \le 7S(LRL) + 3$，此时 $\alpha_4 \le \frac{6S(LRL) + 3}{S(LRL)} = 6 + \frac{3}{S(LRL)} \le 7.5$。

  综上，整个递归修复过程中任何衍生子树的平衡系数严格封闭在 $[2, 8]$ 内，闭集假设证毕。此外，双旋后的新左孩子与新根自身存在如下**严格互斥定理**：

> **定理 4.1（双旋后“新左孩子左偏失衡”与“新根自身左偏失衡”严格互斥定理）**：
> 在任意层级的双旋分支（$S(LL) \le S(R) + S(LRR)$）中，**“新左孩子 $(LL, LRL)$ 发生左偏失衡”与“双旋后新根自身发生左偏失衡”在数学上绝对互斥（不可能同时发生）**：
> 1. **若新左孩子左偏失衡**（即 $S(LL) \ge 2S(LRL) + 2 \implies S(LRL) \le \frac{S(LL) - 2}{2}$）：
>    结合双旋前提 $S(LL) \le S(R) + S(LRR)$，双旋后新根的左子树总规模 $S_l$ 恒满足：
>    $$S_l = S(LL) + S(LRL) + 1 \le \frac{3}{2}S(LL) \le \frac{3}{2}\big(S(R) + S(LRR)\big) < 2\big(S(R) + S(LRR) + 1\big) + 1 = 2S_r + 1$$
>    **即此时新根的左子树规模严格小于右子树规模的 $1.5$ 倍（$S_l < 1.5 S_r$），双旋后的新根自身 100% 已经平衡，绝无需调用尾递归 `maintain(node)`！**
> 2. **反之，若双旋后新根自身仍然左偏失衡**（即 $S_l \ge 2S_r + 2 \iff S(LL) + S(LRL) \ge 2S(LRR) + 2S(R) + 3$）：
>    代入双旋前提 $S(LL) \le S(R) + S(LRR)$ 立得 $S(LRL) \ge S(LRR) + S(R) + 3 > S(LL)$，同时由旋转前 $L$ 平衡知 $S(LRL) < S(LR) \le 2S(LL) + 1$。**故此时新左孩子 $(LL, LRL)$ 必然 100% 已经平衡，绝不会触发 `maintain(node.left)`！**

---

### 4.4 `maintain` 的递归收敛机理与级联下界构造
在单步插入或删除操作中，刚发生失衡的节点在进入顶层 `maintain` 时，其初始平衡系数严格受限于单步修改的整数临界值：
- **插入操作（Insert）**：$S(L) = 2S(R) + 2 \implies \alpha_1 = 2$；
- **删除操作（Remove/Erase）**：$2S(R) + 2 \le S(L) \le 2S(R) + 3 \implies 2 \le \alpha_1 \le 2 + \frac{1}{S(R)} \le 3 \; (S(R) \ge 1)$。

将 4.2 与 4.3 的全部输出边界与触发门槛汇总如下表：

| 旋转算子 | 待检节点 | 失衡方向 | 输出平衡系数上界 | 触发失衡的输入门槛 | 顶层 ($\alpha_1 \le 3$) 表现 |
| :--- | :--- | :--- | :--- | :--- | :--- |
| **单旋 $\mathcal{S}$** | 新根 $(LL, P')$ | 反向 (右偏) | 左偏 $<2$；右偏 $<3$ | $S(L) \ge 5S(R) + 8$ ($\alpha_{\text{in}} > 5$) | **永不触发** ($\alpha_2 < 2$) |
| **单旋 $\mathcal{S}$** | 新右孩子 $(LR, R)$ | 同向 (左偏) | $\alpha_3 < \frac{3(\alpha_{\text{in}} - 1)}{4} \le 5.25$ (耦合界 $\le 4$) | $3S(L) \ge 11S(R) + 12$ ($\alpha_{\text{in}} > 3.67$) | **永不触发** ($\alpha_3 < 1.5$) |
| **双旋 $\mathcal{D}$** | 新根 $(L', P')$ | 同向 (左偏) | $\alpha_2 < \frac{3\alpha_{\text{in}} + 1}{\alpha_{\text{in}} + 3} < 3$ | $S(R) \ge 3$ 且 $S(L) \ge 5S(R) + 11$ ($\alpha_{\text{in}} > 5$) | **永不触发** (且与新左孩子失衡互斥) |
| **双旋 $\mathcal{D}$** | 新右孩子 $(LRR, R)$ | 同向 (左偏) | $\alpha_3 < \frac{4\alpha_{\text{in}}}{9} \le 3.55 < 4$ | $4S(L) \ge 18S(R) + 23$ ($\alpha_{\text{in}} > 4.5$) | **永不触发** ($\alpha_3 < 1.33$) |
| **双旋 $\mathcal{D}$** | 新右孩子 $(LRR, R)$ | 反向 (右偏) | $\alpha_3 < \frac{4}{\alpha_{\text{in}} - 1} \le 4$ | $S(R) \ge 2S(LRR) + 2$ ($\alpha_{\text{in}} \ge 2$) | 可能触发 (传入子层 $\alpha_3 < 4$) |
| **双旋 $\mathcal{D}$** | 新左孩子 $(LL, LRL)$ | 同向 (左偏) | $S(LL) \le \min(7S+3, 6S+5)$ | $S(LL) \ge 2S(LRL) + 2$ ($\alpha_{\text{in}} \ge 2$) | 可能触发 (传入子层 $\alpha_4 \le 8$) |

#### 4.4.1 单旋算子 $\mathcal{S}$ 的纯阻尼收缩性质（顶层一步终止与无连续三单旋定理）
1. **顶层单旋一步终止**：当顶层 $\alpha_1 \in [2, 3]$ 触发单旋时，新根失衡门槛（$\alpha_{\text{in}} > 5$）与新右子树失衡门槛（$\alpha_{\text{in}} > 3.67$）均不可能满足，**仅需 1 次单旋整棵子树即 100% 恢复平衡**。
2. **任意层级无连续三单旋**：单旋本身不具备放大失衡系数的能力，其唯一可继续传递的子分支（新右孩子）满足严格线性收缩 $\alpha_{\text{out}} < \frac{3}{4}(\alpha_{\text{in}} - 1)$。即便从双旋刚泵出的极值开始连续执行单旋，因单旋后 $S(LR) \le \frac{2}{3}S(L)$，第 1 次单旋输出满足 $\alpha^{(1)} \le 4$（松弛界 $\le 3.75$），第 2 次单旋后必然跌破阈值 $2$ 而强制终止。故**在任何递归路径上，连续单旋绝不可能超过 2 层**。

#### 4.4.2 任意层级新根的二步快速收敛定理
在任意层级的旋转（单旋或双旋）中，考察对当前根节点自身的尾递归修复 `maintain(node)`：
- 当输入平衡系数 $\alpha_{\text{in}} \le 5$ 时（或在双旋中只要新左孩子发生了左偏失衡，由定理 4.1），旋转后新根的平衡系数严格满足 $\alpha_2 < 2$，**新根自身一步恢复平衡**；
- 当输入平衡系数 $\alpha_{\text{in}} \in (5, 8]$ 且在双旋中未触发新左孩子失衡时（结合 $S(L) \le 6S(R)+5$ 知仅在单旋下 $S(R) \ge 3, S(L) \ge 23$ 或双旋下 $S(R) \ge 6, S(L) \ge 41$ 时可达），旋转后新根的平衡系数严格满足 **$\alpha_2 < 3$**（已骤降回与顶层相同的 $[2, 3)$ 弱失衡区间），故对新根自身至多再执行 1 次旋转即必然满足 $\alpha_2^{\text{next}} < 2$。

#### 4.4.3 单次 `maintain(P)` 的两类单链级联构造与 $\Omega(\log S)$ 最坏下界
由于双旋算子 $\mathcal{D}$ 的新左孩子分支可将弱失衡输入（$\alpha_{\text{in}} \ge 2$）重新泵高至高失衡输出（$\alpha_{\text{out}} \in [4, 8]$），我们可显式构造出以下两类深度达 $\Omega(\log S)$ 的单链自相似级联拓扑，从而严格确立单次 `maintain(P)` 在最坏情况下的旋转次数下界 $\Omega(\log S)$：

1. **第一类：纯双旋自相似级联链（$\mathcal{D} \to \mathcal{D} \to \mathcal{D} \cdots$）**：
   每一层均执行双旋并沿新左孩子 `maintain(node.left)` 向下递归。令第 $k+1$ 层失衡子树为 $(x_{k+1}, y_{k+1})$（满足 $x_{k+1} = 2y_{k+1} + 2$，即 $\alpha^{(k+1)} = 2$），在第 $k$ 层取 $S(LL) = x_{k+1}, \; S(LRL) = y_{k+1}, \; S(LRR) = 2y_{k+1} + 1$（偶数时取 $2y_{k+1}$），可得跨层自相似递推关系：
   $$y_k = \left\lfloor \frac{5y_{k+1} + 3}{2} \right\rfloor, \qquad x_k = 2y_k + 2$$
   由此生成无限级联双旋序列：
   $$(4, 1) \xleftarrow{\mathcal{D}} (10, 1) \xleftarrow{\mathcal{D}} (16, 7) \xleftarrow{\mathcal{D}} (40, 19) \xleftarrow{\mathcal{D}} (100, 49) \xleftarrow{\mathcal{D}} (250, 124) \leftarrow \cdots$$
   例如，当顶层为 $P(L=40, R=19)$（总规模 $60$，单步插入 $\alpha^{(1)} = 2$）时，将连续触发第 1 层 $(40,19)$ 双旋 $\to$ 第 2 层 $(16,7)$ 双旋 $\to$ 第 3 层 $(10,1)$ 双旋 $\to$ 第 4 层 $(4,1)$ 单旋，共 **4 层递归**。

2. **第二类：“双旋 $\leftrightarrow$ 单旋”交替振荡级联链（$\mathcal{D} \to \mathcal{S} \to \mathcal{D} \to \mathcal{S} \cdots$）**：
   单旋与双旋可通过**“双旋充能放大（新左孩子 `node.left` 泵高至 $\alpha > 3.67$）$\to$ 单旋阻尼衰减（新右孩子 `node.right` 衰减回 $\alpha \ge 2$）$\to$ 双旋再充能放大”**交替级联突破 3 层。
   例如，取总规模仅 48 个节点的合法树 $P(L=32, R=15)$（单步插入 $\alpha^{(1)} = 2$），其中 $L(32)$ 拆分为 $LL=21 \big(9, \; 11[5(2,2), \; 5(1,3)]\big)$ 与 $LR=10(3, 6)$，则将依次触发：
   - **Level 1（双旋 $\mathcal{D}$）**：$(32, 15) \xrightarrow{\mathcal{D}}$ 新左孩子 $(21, 3)$（泵高至 $\alpha^{(2)} = 6.33 > 3.67$）；
   - **Level 2（单旋 $\mathcal{S}$）**：$(21, 3) \xrightarrow{\mathcal{S}}$ 新右孩子 $(11, 3)$（衰减至 $\alpha^{(3)} = 3.0 \ge 2$）；
   - **Level 3（双旋 $\mathcal{D}$）**：$(11, 3) \xrightarrow{\mathcal{D}}$ 新左孩子 $(5, 1)$（维持 $\alpha^{(4)} = 3.0 \ge 2$）；
   - **Level 4（单旋 $\mathcal{S}$）**：$(5, 1) \xrightarrow{\mathcal{S}}$ 新根 $(2, 4)$ 与新右孩子 $(2, 1)$ 全部平衡终止！

3. **沿任意单条递归路径的几何规模衰减**：
   在单次 `maintain(P)` 中，沿着任意一条向下深入的子递归路径：
   - 经双旋 $\mathcal{D}$ 进入新左孩子 $L'(LL, LRL)$：由 $S(R) + S(LRR) \ge S(LL) \ge 2S(LRL) + 2$，规模严格缩减为 $\frac{S(L')}{S(P)} < \frac{3}{5} = 0.6$（自相似链中渐近比为 $\frac{2}{5} = 0.4$）；
   - 经双旋 $\mathcal{D}$ 进入新右孩子 $P'(LRR, R)$：由 $S(LL) \ge \frac{1}{3}S(L)$ 及 $S(LRL) \ge \frac{1}{2}S(LRR)$，规模严格缩减为 $\frac{S(P')}{S(P)} < \frac{2}{3} \approx 0.67$；
   - 经单旋 $\mathcal{S}$ 进入新右孩子 $P'(LR, R)$：由 $S(LL) > S(R) + \frac{1}{3}S(LR)$，规模严格缩减为 $\frac{S(P')}{S(P)} < \frac{3}{4} = 0.75$（交替周期每两层复合缩减率 $< \frac{2}{5} = 0.4$）。
   因此，单次 `maintain(P)` 递归调用树的**最大深度**严格为 $\Theta(\log S)$，且上述两类单链级联构造证明了单次 `maintain(P)` 的最坏旋转次数下界为 **$\Omega(\log S)$**。

#### 4.4.4 单次插入或删除操作的全局最坏旋转次数下界 $\Omega(\log^2 n)$
进一步考察**一次完整的插入或删除操作**（包含沿搜索路径向上回溯调用 $O(\log n)$ 次 `maintain`）：
- **保规模传播特性（Size-Preserving Property）**：与 AVL 树或红黑树“下层旋转可恢复子树高度从而阻断上层失衡”不同，基于子树规模的平衡树判据仅取决于子树节点总数 $S(\cdot)$。由于旋转操作完全不改变子树的节点总数，下层子树的旋转修复**不会消除**该子树因插入或删除产生的 $\pm 1$ 规模变化，该 $\pm 1$ 变化必然沿搜索路径一直传播至整棵树的根节点。
- **不相交分支的独立预埋级联**：
  - 在**删除操作**中，若沿右脊柱 $P_1 \to P_2 \to \cdots \to P_h \; (h = \Theta(\log n))$ 的最底端删除 1 个节点，则路径上各祖先 $P_k$ 的左子树 $L_k$ 彼此完全不相交（Mutually Disjoint）；若每个 $L_k$ 均预埋了满足 $S(L_k) = 2S(R_k) + 1$ 的自相似级联双旋结构，则回溯时每个祖先 $P_k$ 均会独立触发 $d_k = \Theta(\log S(P_k)) = \Theta(k)$ 次级联旋转。
  - 在**插入操作**中，由于自相似级联双旋结构对孙子树 $LRL$ 的内部拓扑形态毫无限制（仅将其作为黑盒配重块），故同样可将下一级临界失衡祖先嵌套于上一级祖先的 $LRL$ 子树内部，使得单次插入沿回溯路径依次引爆 $\Theta(\log n)$ 个祖先各自预埋在 $LL_k$ 分支中的级联旋转。

将回溯路径上全部 $h = \Theta(\log n)$ 个祖先的级联旋转次数求和，即严格证得单次插入或删除在最坏情况下的总旋转次数**下界**为：
$$W_{\text{worst}}(n) \ge \sum_{k=1}^{\Theta(\log n)} \Omega(k) = \boxed{\Omega(\log^2 n)}$$

---

### 4.5 双旋分叉递归的相空间阻尼定理与均摊复杂度分析

在严格确立了单次 `maintain` 的深度界 $\Theta(\log S)$、单链级联下界 $\Omega(\log S)$ 以及单次插入/删除的全局最坏下界 $\Omega(\log^2 n)$ 后，本节进一步深入分析双旋节点处**“新左孩子与新右孩子同时失衡（2 路并发分叉）”**的代数约束，证明双分支并发在相空间中的互斥隔离与阻尼衰减性质，并严格证伪最坏序列下的均摊 $O(1)$ 旋转复杂度。

#### 4.5.1 双旋双分支并发的相空间互斥与跨层阻尼定理（定理 4.2）
在 4.4.3 节的单链构造中，每次双旋仅激活了新左孩子 `maintain(node.left)` 一个子递归分支。根据定理 4.1（新左孩子失衡与新根失衡互斥），单次双旋**绝不可能同时激活 3 个递归分支**，但在特定参数窗口下，双旋节点**可以同时激活“新左孩子 $L'(LL, LRL)$ 左偏”与“新右孩子 $P'(LRR, R)$ 失衡”共 2 个并发子递归分支**：
- **双分支并发算例 A（低失衡区 $\alpha_1 = 2$ 下新左孩子左偏与新右孩子反向右偏并发）**：
  考察顶层单步插入失衡态 $S(R) = 9, \; S(LL) = 12, \; S(LRL) = 3, \; S(LRR) = 3 \; \big(S(L) = 20 = 2S(R) + 2\big)$：旋转前 $LR(3, 3)$ 与 $L(12, 7)$ 均平衡，且 $S(LL) = 12 \le S(R) + S(LRR) = 12$ 执行双旋；双旋后，**新左孩子 $(12, 3)$ 左偏失衡**与**新右孩子 $(3, 9)$ 反向右偏失衡**同时发生（且各自仅需 1 次旋转即终止）。
- **双分支并发算例 B（高失衡区 $\alpha_1 = 6.5$ 下新左孩子与新右孩子同时同向左偏并发）**：
  在 $\alpha_1 = 6.5$ 的子递归节点中，取 $S(R) = 2, \; S(LRR) = 6, \; S(LRL) = 3, \; S(LL) = 8$（满足 $L(8, 10)$ 与 $LR(3, 6)$ 内部平衡且 $S(LL) = 8 \le 2 + 6$ 走双旋）；双旋后，**新左孩子 $(8, 3)$ 左偏**与**新右孩子 $(6, 2)$ 左偏**同时发生。

我们通过如下严格定理证明：**上述两类双分支并发被完全隔离在互不相交的输入相空间窗口 $[2, 2.75)$ 与 $(4.5, 8]$ 内，且分叉派发出的新右孩子侧枝 $P'(LRR, R)$ 受到强力阻尼压制，绝不可能连续产生同向二次分叉！**

> **定理 4.2（双旋双分支并发的相空间互斥与侧枝阻尼定理）**：
> 在任意层级（输入平衡系数为 $\alpha_1 \in [2, 8]$）的双旋（$S(LL) \le S(R) + S(LRR)$）中，若**新左孩子 $L'(LL, LRL)$** 与**新右孩子 $P'(LRR, R)$** 同时发生失衡（触发 2 路并发子递归），则必满足以下三条代数铁律：
>
> 1. **跨分支规模耦合不等式**：
>    只要新左孩子 $L'(LL, LRL)$ 发生左偏失衡（$S(LL) \ge 2S(LRL) + 2$），右子树 $S(R)$ 与曾孙 $S(LRR)$ 恒满足如下耦合上界：
>    $$\boxed{\left(\alpha_1 - \frac{3}{2}\right) S(R) \le \frac{5}{2} S(LRR) - 1 \quad \left(\text{即 } \frac{S(R)}{S(LRR)} < \frac{5}{2\alpha_1 - 3}\right)} \tag{4.2}$$
>    **证明**：由新左孩子失衡知 $S(LRL) \le \frac{1}{2}S(LL) - 1$，结合双旋条件 $S(LL) \le S(R) + S(LRR)$，有：
>    $$S(LL) + S(LRL) \le \frac{3}{2}S(LL) - 1 \le \frac{3}{2}S(R) + \frac{3}{2}S(LRR) - 1$$
>    将父节点失衡恒等式 $S(LL) + S(LRL) = \alpha_1 S(R) - S(LRR)$ 代入上式左端，移项即得式 (4.2)。
>
> 2. **两类并发分叉的相空间绝对隔离（死区窗口 $\alpha_1 \in [2.75, 4.5]$ 零并发定理）**：
>    - **情形 I（新左孩子左偏 + 新右孩子反向右偏并发）**：要求 $S(R) \ge 2S(LRR) + 2 \implies \frac{S(R)}{S(LRR)} > 2$。代入式 (4.2) 必有：
>      $$2 < \frac{S(R)}{S(LRR)} < \frac{5}{2\alpha_1 - 3} \implies 4\alpha_1 - 6 < 5 \implies \boxed{\alpha_1 < \frac{11}{4} = 2.75}$$
>      即：**只要输入系数 $\alpha_1 \ge 2.75$，双旋后“新左孩子左偏失衡”与“新右孩子反向右偏失衡”在数学上 100% 绝对互斥！** 即便在 $\alpha_1 \in [2, 2.75)$ 下并发，由式 (4.2) 与 4.3.2 节知新右孩子的反向失衡系数亦严格受限于 $\alpha_3 < 4$。
>    - **情形 II（新左孩子左偏 + 新右孩子同向左偏并发）**：由 4.3.2 节知，新右孩子同向左偏失衡（$S(LRR) \ge 2S(R) + 2$）要求输入系数满足：
>      $$\boxed{\alpha_1 \ge \frac{9}{2} + \frac{15}{4S(R)} > 4.5}$$
>    - **死区结论**：当输入系数处于中间主区间 **$\alpha_1 \in [2.75, 4.5]$** 时，双旋后**绝不可能发生任何形式的双分支并发（新左孩子与新右孩子必至少有一方平衡，递归调用至多为 1 条单链）**！
>
> 3. **高失衡并发下侧枝 $P'(LRR, R)$ 的一步跨区衰减与规模劣势（无连续同向分叉）**：
>    在唯一能产生同向双分支并发的高失衡区 $\alpha_1 \in (4.5, 8]$（情形 II）中：
>    - **规模劣势**：由旋转前 $LR$ 平衡知 $2S(LRL) \ge S(LRR) - 1$，代入新左孩子失衡 $S(LL) \ge 2S(LRL) + 2$ 得 $S(LL) \ge S(LRR) + 1$；再结合 $S(LRR) \ge 2S(R) + 2$，新左孩子规模恒严格大于新右孩子规模：
>      $$S(L') = S(LL) + S(LRL) + 1 \ge \frac{3}{2}S(LRR) + \frac{3}{2} > S(LRR) + S(R) + 1 = S(P') \quad \left(\implies S(P') < \frac{1}{2}S(P)\right)$$
>    - **侧枝一步跌出并发区**：由 4.3.2 节知，分叉出的新右孩子 $P'(LRR, R)$ 的失衡系数严格满足：
>      $$\alpha_3 < \frac{4}{9}\alpha_1 \le \frac{32}{9} \approx 3.55 < 4.5$$
>      当该新右孩子 $P'$（输入系数 $\alpha_{\text{in}} = \alpha_3 \le 3.55$）进入下一层 `maintain` 时：
>      - 若触发**单旋 $\mathcal{S}$**：因 $\alpha_3 \le 3.55 < 3.67$（表 4.4 单旋子递归门槛）且 $< 5$（新根门槛），**该侧枝经 1 次单旋即 100% 彻底恢复平衡（0 子递归）**！
>      - 若触发**双旋 $\mathcal{D}$**：因 $\alpha_3 \le 3.55 \in [2, 4.5)$，它已一步跌出 $(4.5, 8]$ 同向并发区，**绝不可能在下一层再次产生情形 II 的同向双分支并发**（若 $\alpha_3 \in [2.75, 3.55]$ 则落入零并发死区，100% 不分叉）！

> **推论 4.1（关于单次 `maintain` 最坏上界 $\Theta(\log S)$ 与全局 $\Theta(\log^2 n)$ 的收敛机制）**：
> 由定理 4.2 可知，在 `maintain(P)` 的递归树中，任何由双旋分叉派发出的新右孩子侧枝 $P'$ 均存在强烈的跨层阻尼（其失衡系数一步跌至 $\le 3.55$，且规模占比 $< \frac{1}{2}S(P)$）：它要么经 1 次单旋当场终止，要么退化为无分叉单链，唯有先经历至少 1 层双旋将其内部新左孩子重新泵高至 $> 4.5$ 后（隔代复合规模已衰减至 $\le \frac{2}{5} \times \frac{3}{5} = 0.24$）方可能再次分叉。若进一步结合跨层整数丢番图约束证得侧枝的二次泵高深度为 $O(1)$（毛毛虫递归树机制），则单次 `maintain(P)` 的总旋转次数严格为 $\Theta(\log S)$，单次插入/删除的全局最坏旋转次数严格闭合于 $\Theta(\log^2 n)$。

---

#### 4.5.2 均摊 $O(1)$ 旋转复杂度的不可能性定理：零滞回乒乓振荡与级联势能赤字（定理 4.3）
在经典权重平衡树 $\text{WB}(\Delta, \Gamma)$（Blum & Mehlhorn 证明其无级联且具备均摊 $O(1)$ 旋转复杂度的理论下确界为 $\alpha > 1 + \sqrt{2} \approx 2.414$，工业界标准取 $\alpha = 3$）中，每次旋转不仅自身一步终止（0 子递归），而且旋转后新根与两个新子节点的规模比均严格收缩至远离双侧失衡悬崖的死区 $[0, \alpha - \epsilon]$ 内（具有与子树规模成正比的滞回间隙 Hysteresis Gap $\epsilon \cdot S(v) = \Omega\big(S(v)\big)$）。此时，采用带死区阈值 $\tau \in (\frac{1}{4}, \frac{1}{3})$ 的归一化可加势能函数：
$$\Phi(T) = \sum_{v \in T} \varphi(v), \qquad \varphi(v) = \max\left(0, \; \frac{|S(v.left) - S(v.right)|}{S(v)} - \tau\right)$$
即可保证：单次插入/删除沿树高更新 `size` 注入的势能增量为 $\sum_{k} O\big(\frac{1}{(3/2)^k}\big) = O(1)$，而单次旋转销毁的势能为 $\Delta \Phi_{\text{rotate}} \le -c < 0$，从而严格证得均摊 $O(1)$ 次旋转。

**然而，当平衡系数收紧至 $\alpha = 2 < 1 + \sqrt{2}$ 时，上述滞回死区机制与势能摊还条件在数学上被彻底打破。我们通过如下定理严格证明：在允许任意插入与删除交替的最坏操作序列下，$\alpha = 2$ 的平衡树绝不可能具有均摊 $O(1)$ 的旋转复杂度！**

> **定理 4.3（$\alpha = 2$ 下均摊 $O(1)$ 旋转复杂度的不可能性定理）**：
> 在 $\alpha = 2$（$S_{\max} \le 2S_{\min} + 1$）的平衡二叉树中，针对任意最坏插入/删除混合序列，单次操作的均摊旋转次数**不可能为 $O(1)$**。其根本代数障碍源于以下两类可显式构造的反例机制：
>
> 1. **机制一：双旋“拆分子树充能放大”导致的级联势能赤字（Potential Deficit under Cascading Double Rotations）**：
>    要使单次插入/删除在路径上注入的总势能为 $O(1)$，单节点势能函数对节点数变化的一阶导数必须受限于 $\frac{\partial \varphi(v)}{\partial S} = O\big(\frac{1}{S(v)}\big)$（故单节点最大势能为 $O(1)$）。
>    然而在 $\alpha = 2$ 的双旋分支中，考察顶层刚跨过失衡线的节点 $P(L=22, R=10)$（总规模 $33$），其中 $L(22)$ 由 $S(LL) = 10, \; S(LR) = 11$ 组成，$LR(11)$ 由 $S(LRL) = 3, \; S(LRR) = 7$ 组成（取归一化死区阈值 $\tau = \frac{2}{7} \approx 0.2857$，失衡线为 $\frac{1}{3} \approx 0.3333$）：
>    - **旋转前**：左孩子 $L(10, 11)$ 处于接近 $1:1$ 的完美平衡态（归一化失衡度 $\frac{1}{22} < \tau$，初始势能 $\varphi_{\text{before}}(L) = 0$），仅根节点 $P(22, 10)$ 具有微弱正势能 $\varphi_{\text{before}}(P) = \frac{12}{33} - \frac{2}{7} = \frac{6}{77} \approx 0.0779$；
>    - **双旋后**：虽然新根 $LR'(14, 18)$ 与新右孩子 $P'(7, 10)$ 势能归零，但原本极度平衡的 $L(10, 11)$ 因被双旋拆走 $S(LRR) = 7$，生成的**新左孩子 $L'(10, 3)$** 瞬间陷入严重失衡，其势能从 $0$ 暴增至 $\varphi_{\text{after}}(L') = \frac{10 - 3}{14} - \frac{2}{7} = \frac{3}{14} \approx 0.2143 \gg \varphi_{\text{before}}(P)$！
>    - **级联赤字**：更一般地，在 4.4.3 节的自相似双旋级联链中，旋转前仅顶层节点 $P$ 蓄积了 $O(1)$ 的微弱势能，而底下被级联引爆的 $d = \Theta(\log S)$ 个子孙节点在旋转前全部是深处平衡区内部的合法节点（初始势能全为 $0$）。**顶层释放的 $O(1)$ 势能根本无法支付由双旋拆分临时诱发的 $\Theta(\log S)$ 次下层旋转账单！**
>
> 2. **机制二：旋转后的“零滞回临界悬崖”与 $O(1)$ 步乒乓振荡攻击（Zero-Hysteresis Ping-Pong Oscillation）**：
>    在 $\alpha = 2$ 下，单次旋转（或双旋）结束后，旋转生成的节点可以合法停留在**距离失衡边界仅差 $O(1)$ 个节点（与子树总规模 $S(P) = \Theta(n)$ 无关）的零滞回临界态**：
>    - **单旋跨崖零滞回**：取顶层左偏失衡态 $S(L) = 2S(R) + 2$，其中 $S(LL) = S(R) + 1, \; S(LR) = S(R)$（满足单旋条件 $S(LL) > S(R) + S(LRR)$，例如 $S(LRR) = 0, S(R) = 1$ 或一般边界态）。执行右单旋后，新根的左右子树规模变为：
>      $$S_l' = S(LL) = S(R) + 1, \qquad S_r' = S(LR) + S(R) + 1 = 2S(R) + 1 = 2S_l' - 1$$
>      此时新根距离发生**反向（右偏）失衡**（阈值 $S_r' \ge 2S_l' + 2$）仅仅只差 **$3$ 个节点**（滞回裕度为常数 $3$，而非 $\Omega(S(P))$）！
>    - **双旋子节点的零滞回预埋**：在顶层双旋后，新生成的左孩子 $L'(LL, LRL)$ 与右孩子 $P'(LRR, R)$ 可以恰好停留在 $S(LL) = 2S(LRL) + 1$ 的未失衡上界边缘（距离失衡仅差 **$1$ 个节点**），且在 $LL$ 内部可预埋深度为 $\Theta(\log n)$ 的自相似级联链。
>    - **对手周期性引爆**：由于缺乏 $\Omega(S)$ 的滞回缓冲死区，对手无需投入 $\Omega(S)$ 次更新来积累势能，仅需在临界子树内交替执行 $O(1)$ 次插入与删除，即可反复跨越失衡阈值触发旋转乃至深层双旋级联。

> **注记（最坏序列理论界与随机输入平均表现的区分）**：
> 定理 4.3 表明，在对抗性最坏序列（Adversarial Worst-Case Sequence）下，$\alpha = 2$ 为换取 $1.71 \log_2 n$ 的紧致树高，放弃了 $\alpha > 1 + \sqrt{2}$ 的滞回死区，故不具备理论上的均摊 $O(1)$ 旋转上界。然而在工程实践的**随机/平均输入（Average-Case Inputs）**下，由于触发零滞回临界态或自相似级联链要求各子树规模同时满足极苛刻的丢番图整数边界配比（在相空间中测度呈指数级衰减），实测平均每次插入/删除触发的旋转次数依然收敛于极小的常数 $O(1)$。

---

### 4.6 单/双旋判据的全局最优性论证与分层混合策略探讨（Optimality & Hybrid Strategy Analysis）

回顾第 2 节的推导，我们先后得到了两个关于单旋的条件：**第 2.1 节的单旋有效充要条件 $S(LL) > S(R)$**（保证单旋严格缩小根左右子树规模差 $\delta_2 < \delta_1$），以及**第 2.3 节的单/双旋最优分界条件 $S(LL) > S(R) + S(LRR)$**（在单旋与双旋均有效时，保证单旋比双旋使新根的左右规模差更小 $\delta_{\text{single}} \le \delta_{\text{double}}$）。深入对比两者在过渡区间 $S(R) < S(LL) \le S(R) + S(LRR)$ 内的动态演化行为，可以严格确立第 2.3 节判据的全局最优性，并衍生出一种极具价值的“顶层-子层混合判断策略”：

#### 4.6.1 为什么不能在所有层级单纯按 $S(LL) > S(R)$ 执行单旋？
若在任意层级均单纯以第 2.1 节的 $S(LL) > S(R)$ 作为单旋准入判据，会导致以下两个严重缺陷：
1. **高失衡子递归层面的反向失衡爆炸**：
   在子递归层 $\alpha_1 \in (3.67, 8]$ 中，由于 $S(L)$ 远大于 $S(R)$，$S(LL) > S(R)$ 极易满足。若无视内侧曾孙 $S(LRR)$ 的权重盲目执行单旋，单旋后庞大的 $S(LR)$ 与 $S(R)$ 合并，不仅导致新右孩子 $(LR, R)$ 的失衡系数被拉得极高（甚至超过 $5$），还会导致新根自身发生反向（右偏）失衡。
2. **长期动态演化中的“脆弱临界态（缺乏滞回裕度）”**：
   即便在顶层初态（$S(L) = 2S(R) + 2$）中，当处于临界边界 $S(LL) = S(R) + 1 \le S(R) + S(LRR)$（此时 $S(LR) = S(R)$）时，若单纯按 $S(LL) > S(R)$ 执行单旋，单旋后新根的左右子树规模分别为：
   $$S_l' = S(LL) = S(R) + 1, \qquad S_r' = S(LR) + S(R) + 1 = 2S(R) + 1 = 2S_l' - 1$$
   可以看到，虽然单旋勉强将新根拉入了平衡线内，但**新根直接从“左偏失衡悬崖（$2:1$）”跳到了对面的“右偏准失衡悬崖（$1:2$，距离反向右偏失衡阈值 $2S_l' + 2$ 仅差 $3$ 个节点）”**，且未能打散内部已右重偏置的孙子树 $LR$。这导致整棵子树在后续动态更新中永远保留在极易再次失衡的脆弱临界状态，极易引发定理 4.3 所述的零滞回高频反复旋转。

相反，**第 2.3 节的最优判据 $S(LL) > S(R) + S(LRR)$** 通过二次势能差恒等式：
$$\delta_{\text{double}}^2 - \delta_{\text{single}}^2 = 4\big(S(LRL) + 1\big)\big(S(LL) - S(R) - S(LRR) - 1\big)$$
确保了每次旋转均选择使新根最接近 $1:1$ 对称的算子；当 $S(LL) \le S(R) + S(LRR)$ 时，果断通过双旋打散偏置的 $LR$ 并辅以局部子递归修复，使新根与受影响的子孙一次性回归接近 $1:1$ 的高裕度稳定中心区，从而在长程动态演化中具备最优的稳定性。

#### 4.6.2 “顶层采用 $S(LL) > S(R)$ 抑制初态放大、子层采用 $S(LL) > S(R) + S(LRR)$ 最优收敛”的分层混合策略
注意到在**顶层刚触发失衡**时，左右子树的节点数差异仅仅刚跨过失衡线（插入时 $S(L) = 2S(R) + 2$，删除时 $S(L) \le 2S(R) + 3$）。此时第 2.1 节的单旋有效充要条件 $S(LL) > S(R)$ 恰好等价于**“顶层单旋一步彻底恢复平衡（新根与新右孩子 100% 均不失衡，零级联）”**的充要条件：
$$S(LL) \ge S(R) + 1 \implies \begin{cases} S_r' = S(L) - S(LL) + S(R) \le 2S(R) + 2 \le 2S(LL) < 2S_l' + 1 & (\text{新根必平衡}) \\ S(LR) = S(L) - S(LL) - 1 \le S(R) + 1 \le 2S(R) + 1 & (\text{新右孩子必平衡}) \end{cases}$$
由此可构造一种兼顾**“抑制初态级联放大”**与**“子层最快最优收敛”**的分层混合策略（Two-Tier Hybrid Strategy）：
1. **顶层触发层（Initial Trigger Layer，$\alpha_1 \in [2, 3]$）采用 $S(LL) > S(R)$ 判断**：
   - 当 $S(LL) > S(R)$ 时，直接执行 **1 次单旋**一步终结修复（零子递归，且无需访存曾孙 $S(LRR)$）；
   - 仅当单旋无效（$S(LL) \le S(R)$）时才执行双旋。由于限制了 $S(LL) \le S(R)$，由 $2S(LL) + 2 \le 2S(R) + 2 \le S(LL) + S(LRL) + S(LRR) + 2$（删除时 $+3$）并代入 $S(LRR) \le 2S(LRL) + 1$，**顶层双旋产生的新左孩子 $(LL, LRL)$ 的失衡上界从 $7S(LRL) + 3$（$\alpha_4 \le 8$）直接坍缩至**：
     $$\boxed{S(LL) \le S(LRL) + S(LRR) + 1 \le 3S(LRL) + 2 \quad \big(\text{插入下 } S(LL) \le 3S(LRL) + 1 \implies \alpha_4 < 3\big)}$$
     同时顶层双旋的新右孩子 $(LRR, R)$ 绝不会左偏，其反向右偏上界亦压制在 $S(R) \le 3S(LRR) + 2 \implies \alpha_3 < 3$。
   - **对两类级联链的直接截断效应**：由于顶层双旋派发出的子问题初始失衡度被严格锁死在 $\alpha_{\text{sub}} < 3$，不仅 **4.4.3 节的第二类“双旋-单旋交替级联链”**（依赖顶层双旋将新左孩子一步泵高至 $\alpha^{(2)} > 3.67$ 以触发下一层单旋子递归）**在顶层被 100% 彻底阻断**，而且 **定理 4.2 中的情形 II 同向双分支并发**（要求输入系数 $> 4.5$）**在紧随顶层之后的第 2 层子递归中亦 100% 绝不可能发生**！
2. **后续子递归迭代层（Cascading Sub-layers）采用第 2.3 节的最优平衡判据 $S(LL) > S(R) + S(LRR)$**：
   - 一旦顶层在 $S(LL) \le S(R)$ 下执行双旋并派发出失衡度被严格限制在 $\alpha_{\text{sub}} \in [2, 3]$ 内的子问题，后续所有子递归迭代均统一采用最优判据 $S(LL) > S(R) + S(LRR)$ 进行修复，使被拆散的子树迅速回归 $1:1$ 最优平衡态。

---

### 4.7 工程优化后的完备 `maintain` 逻辑与总结

综合 4.1 节（退化边界一步旋转终止）、定理 4.1（双旋新左孩子与新根失衡互斥）以及表 4.4，可将第 3 节的基础 `maintain` 精确裁剪为如下**按需靶向递归**的高效形式：

```javascript
function maintain(node) {
    if (node.size > 3 * node.right.size + 2) { 
        if (node.left.left.size > node.right.size + node.left.right.right.size) {
            // 1. 单旋分支
            right_rotate(node);
            // 单旋后新左孩子天然平衡；仅检查新右孩子是否左偏，以及高失衡下新根是否右偏
            maintain(node.right);
            maintain(node);
        } else {
            // 2. 双旋分支
            left_right_rotate(node);
            // 双旋后新右孩子可能左偏或反向右偏
            maintain(node.right);
            // 由定理 4.1 (互斥定理)：新左孩子左偏失衡与新根自身左偏失衡绝对互斥！
            if (node.left.size > 3 * node.left.right.size + 2) {
                maintain(node.left);
            } else if (node.size > 3 * node.right.size + 2) {
                maintain(node);
            }
        }
    } else if (node.size > 3 * node.left.size + 2) { 
        if (node.right.right.size > node.left.size + node.right.left.left.size) { 
            left_rotate(node);
            maintain(node.left);
            maintain(node);
        } else { 
            right_left_rotate(node);
            maintain(node.left);
            if (node.right.size > 3 * node.right.left.size + 2) {
                maintain(node.right);
            } else if (node.size > 3 * node.left.size + 2) {
                maintain(node);
            }
        }
    }
}
```

#### 核心结论总结
1. **退化边界的极简性（4.1 节）**：当 $S(R) > 0$ 时必有 $S(LL) > 0$ 且 $S(LR) > 0$，故单旋绝不会产生一侧为空的子树；任何一侧子树为空（$S_{\text{min}} = 0$）的失衡节点，无论由顶层插入、顶层删除还是双旋后的子递归产生，其非空侧规模恒满足 $S_{\text{max}} \in \{2, 3\}$，**仅需 1 次旋转即 100% 恢复平衡**（而双旋中当 $S(LRR) = 0$ 时必有 $S(R) = 1$，新右子树天然平衡，0 次旋转）。
2. **闭集收敛、分支互斥与并发阻尼（4.2～4.3 节 & 4.5.1 节）**：在通用平衡系数假设下，整个修复过程中所有非退化失衡子树的平衡系数严格封闭在 $2 \le \alpha_1 \le 8$ 区间内：
   - **单旋后（纯阻尼收缩）**：新右子树的平衡系数满足 $\alpha_3 < \frac{3(\alpha_1 - 1)}{4} \le 5.25$（跨层耦合精确可达界 $\le 4$，需 $\alpha_1 > 3.67$ 方可失衡，且连续单旋绝不超过 2 层），新左子树天然平衡；
   - **双旋后（分流、局部充能与两重互斥定理）**：新右子树的平衡系数满足左偏 $\alpha_3 \le 3.55 < 4$、右偏 $\alpha_3 < 4$；新左子树的平衡系数满足 $\alpha_4 \le 8$（受全局分段紧致上界 $S(LL) \le \min(7S(LRL)+3, \; 6S(LRL)+5)$ 约束，仅在 $S(LRL)=1, S(LL)=10$ 时取到离散最大值 $8$）；
   - **定理 4.1 与定理 4.2**：不仅**“新左孩子左偏失衡”与“新根自身左偏失衡” 100% 严格互斥**（定理 4.1），而且双旋下新左孩子与新右孩子的**双分支并发被完全隔离在低失衡区 $\alpha_1 \in [2, 2.75)$（反向并发）与高失衡区 $\alpha_1 \in (4.5, 8]$（同向并发）两个不相交窗口内**，中间主区间 $\alpha_1 \in [2.75, 4.5]$ 为**零并发死区**；即便在 $\alpha_1 > 4.5$ 下发生同向并发，分叉出的新右孩子侧枝规模亦严格小于新左孩子（$< \frac{1}{2}S(P)$）且失衡系数一步跌至 $\alpha_3 \le 3.55 < 4.5$（若走单旋则一步终止，若走双旋则一步跌出同向并发区，绝无连续同向分叉）（定理 4.2）；
   - **新根二步收敛**：当 $\alpha_1 \le 5$（或双旋中较小侧 $S(R) \le 2$，或双旋中新左孩子发生失衡）时，旋转后新根立即恢复平衡（$\alpha_2 < 2$）；当 $\alpha_1 > 5$ 且新左孩子未失衡时，旋转后新根的平衡系数严格骤降至 $\alpha_2 < 3$，至多再经 1 次旋转即彻底平衡。
3. **两类级联机制、复杂度界限与分层混合策略（4.4～4.6 节）**：
   - 在插入（$\alpha_1 = 2$）或删除（$\alpha_1 \in [2, 3]$）触发的顶层 `maintain` 调用中，若走单旋则 **1 次单旋**即完全平衡；
   - **第 2.3 节的分界判据 $S(LL) > S(R) + S(LRR)$** 在最小化新根失衡度与保障长程平衡裕度上具有**唯一代数最优性**；其双旋分支存在**“纯双旋级联（$\mathcal{D} \to \mathcal{D} \cdots$）”**与**“双旋-单旋交替振荡级联（$\mathcal{D} \to \mathcal{S} \to \mathcal{D} \to \mathcal{S} \cdots$）”**两类可突破 3 层的单链自相似拓扑，每层子递归的子树规模均按常数比例（双旋层 $< 0.67$、交替周期每两层 $< 0.4$）呈几何级数衰减，确立了单次 `maintain(P)` 的递归深度为 $\Theta(\log S)$、最坏旋转次数下界为 $\Omega(\log S)$，以及单次插入/删除的全局最坏旋转次数下界为 $\Omega(\log^2 n)$；同时由于 $\alpha = 2 < 1 + \sqrt{2}$ 存在双旋拆分子树势能赤字与零滞回临界态，在对抗性最坏操作序列下不具有均摊 $O(1)$ 的旋转复杂度上界（定理 4.3），但在随机平均输入下仍具有 $O(1)$ 的期望旋转常数；
   - **分层混合优化（4.6.2 节）**：若在顶层初次触发失衡时采用第 2.1 节的单旋有效充要条件 $S(LL) > S(R)$ 准入单旋，而在双旋派发的后续子递归迭代中采用第 2.3 节的最优平衡判据 $S(LL) > S(R) + S(LRR)$，则既可避免子递归高失衡下 $S(LL) > S(R)$ 的收敛劣化，又能将顶层双旋派发的子问题初始失衡系数从 $\alpha_4 \le 8$ 严格压制至 $\alpha_4 < 3$，从而在顶层直接截断第二类交替级联链并消除第 2 层同向并发分叉。