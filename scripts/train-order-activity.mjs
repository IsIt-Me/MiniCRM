import { readFileSync, writeFileSync } from 'node:fs';

const features = ['lastDays', 'firstDays', 'count90'];
const labels = ['new', 'regular', 'inactive', 'other'];
const path = (name) => new URL('../models/' + name, import.meta.url);

function load(name) {
    const [header, ...lines] = readFileSync(path(name), 'utf8').trim().split(/\r?\n/);
    if (header !== [...features, 'segment'].join(',') || lines.length === 0)
        throw new Error('Invalid header or empty data: ' + name);
    return lines.map((line) => {
        const [last, first, count, label, ...extra] = line.split(',');
        const x = [last, first, count].map(Number);
        if (extra.length || !labels.includes(label) ||
            ![last, first, count].every(s => /^\d+$/.test(s)) ||
            !x.every(Number.isSafeInteger) || x[0] > x[1] ||
            (x[2] > 0) !== (x[0] <= 89))
            throw new Error('Invalid example in ' + name + ': ' + line);
        return {x, label};
    });
}

const countLabels = (rows) => labels.map(label => rows.filter(r => r.label === label).length);
const gini = (rows) => 1 - countLabels(rows).reduce(
    (sum, count) => sum + (count / rows.length) ** 2, 0);

// Fit a small CART-style classification tree. No label rules or chosen thresholds.
function fit(rows, depth = 0) {
    const counts = countLabels(rows);
    const label = labels[counts.indexOf(Math.max(...counts))];
    if (depth >= 4 || gini(rows) < 1e-12) return {label};
    let best;
    const base = gini(rows);
    for (let feature = 0; feature < features.length; ++feature) {
        const values = [...new Set(rows.map(r => r.x[feature]))].sort((a, b) => a - b);
        for (let i = 1; i < values.length; ++i) {
            const threshold = values[i-1] + (values[i] - values[i-1]) / 2;
            const left = rows.filter(r => r.x[feature] <= threshold);
            const right = rows.filter(r => r.x[feature] > threshold);
            if (left.length < 2 || right.length < 2) continue;
            const gain = base - (left.length * gini(left) + right.length * gini(right)) / rows.length;
            if (gain > (best?.gain ?? 0) + 1e-12)
                best = {feature, threshold, left, right, gain};
        }
    }
    if (!best) return {label};
    return {feature: features[best.feature], threshold: best.threshold,
            left: fit(best.left, depth + 1), right: fit(best.right, depth + 1)};
}

function predict(node, x) {
    while (!node.label)
        node = x[features.indexOf(node.feature)] <= node.threshold ? node.left : node.right;
    return node.label;
}

const train = load('order-activity-train.csv');
const test = load('order-activity-holdout.csv');
const seen = new Set(train.map(r => r.x.join(',')));
if (test.some(r => seen.has(r.x.join(',')))) throw new Error('Train/holdout overlap');
const model = {version: 1, source: 'synthetic-demo', tree: fit(train)};
const matrix = labels.map(() => labels.map(() => 0));
for (const {x, label} of test)
    ++matrix[labels.indexOf(label)][labels.indexOf(predict(model.tree, x))];
const correct = matrix.reduce((sum, row, i) => sum + row[i], 0);
console.log('Train:', train.length, 'Holdout:', test.length, 'Correct:', correct + '/' + test.length);
console.log('Confusion matrix: rows = actual, columns = predicted;', labels.join(', '));
console.log(matrix.map(row => row.join(' ')).join('\n'));
writeFileSync(path('order-activity-model.json'), JSON.stringify(model, null, 2) + '\n');
